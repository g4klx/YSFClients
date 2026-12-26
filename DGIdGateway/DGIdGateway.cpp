/*
*   Copyright (C) 2016-2020,2023,2024,2025,2026 by Jonathan Naylor G4KLX
*
*   This program is free software; you can redistribute it and/or modify
*   it under the terms of the GNU General Public License as published by
*   the Free Software Foundation; either version 2 of the License, or
*   (at your option) any later version.
*
*   This program is distributed in the hope that it will be useful,
*   but WITHOUT ANY WARRANTY; without even the implied warranty of
*   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
*   GNU General Public License for more details.
*
*   You should have received a copy of the GNU General Public License
*   along with this program; if not, write to the Free Software
*   Foundation, Inc., 675 Mass Ave, Cambridge, MA 02139, USA.
*/

#include "MQTTConnection.h"
#include "YSFReflectors.h"
#include "DGIdGateway.h"
#include "DGIdNetwork.h"
#include "IMRSNetwork.h"
#include "YSFNetwork.h"
#include "FCSNetwork.h"
#include "UDPSocket.h"
#include "StopWatch.h"
#include "Version.h"
#include "YSFFICH.h"
#include "Thread.h"
#include "Timer.h"
#include "Utils.h"
#include "Log.h"
#include "GitVersion.h"

#if defined(_WIN32) || defined(_WIN64)
#include <Windows.h>
#else
#include <sys/time.h>
#include <unistd.h>
#include <signal.h>
#include <fcntl.h>
#include <pwd.h>
#endif

#if defined(_WIN32) || defined(_WIN64)
const char* DEFAULT_INI_FILE = "DGIdGateway.ini";
#else
const char* DEFAULT_INI_FILE = "/etc/DGIdGateway.ini";
#endif

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <clocale>
#include <cmath>

// In Log.cpp
extern CMQTTConnection* m_mqtt;

static bool m_killed = false;
static int  m_signal = 0;

#if !defined(_WIN32) && !defined(_WIN64)
static void sigHandler(int signum)
{
	m_killed = true;
	m_signal = signum;
}
#endif

const unsigned int UNSET_DGID = 999U;

const unsigned char WIRESX_DGID = 127U;

// DG-IDs with no network of their own that are sent through the YSF
// Gateway on DG-ID 0, keeping their DG-ID, for the systems behind it that
// use the DG-ID (XLX reflectors selecting a module: 10 = A to 35 = Z)
const unsigned int FALLBACK_DGID_FIRST = 1U;
const unsigned int FALLBACK_DGID_LAST  = 99U;

const unsigned char DT_VD_MODE1      = 0x01U;
const unsigned char DT_VD_MODE2      = 0x02U;
const unsigned char DT_VOICE_FR_MODE = 0x04U;
const unsigned char DT_DATA_FR_MODE  = 0x08U;


int main(int argc, char** argv)
{
	const char* iniFile = DEFAULT_INI_FILE;
	if (argc > 1) {
		for (int currentArg = 1; currentArg < argc; ++currentArg) {
			std::string arg = argv[currentArg];
			if ((arg == "-v") || (arg == "--version")) {
				::fprintf(stdout, "DGIdGateway version %s git #%.7s\n", VERSION, gitversion);
				return 0;
			} else if (arg.substr(0, 1) == "-") {
				::fprintf(stderr, "Usage: DGIdGateway [-v|--version] [filename]\n");
				return 1;
			} else {
				iniFile = argv[currentArg];
			}
		}
	}

#if !defined(_WIN32) && !defined(_WIN64)
	::signal(SIGINT,  sigHandler);
	::signal(SIGTERM, sigHandler);
	::signal(SIGHUP,  sigHandler);
#endif

	int ret = 0;

	do {
		m_signal = 0;
		m_killed = false;

		CDGIdGateway* gateway = new CDGIdGateway(std::string(iniFile));
		ret = gateway->run();

		delete gateway;

		switch (m_signal) {
			case 0:
				break;
			case 2:
				::LogInfo("DGIdGateway-%s exited on receipt of SIGINT", VERSION);
				break;
			case 15:
				::LogInfo("DGIdGateway-%s exited on receipt of SIGTERM", VERSION);
				break;
			case 1:
				::LogInfo("DGIdGateway-%s is restarting on receipt of SIGHUP", VERSION);
				break;
			default:
				::LogInfo("DGIdGateway-%s exited on receipt of an unknown signal", VERSION);
				break;
		}
	} while (m_signal == 1);

	::LogFinalise();

	return ret;
}

CDGIdGateway::CDGIdGateway(const std::string& configFile) :
m_callsign(),
m_suffix(),
m_conf(configFile),
m_writer(nullptr),
m_gps(nullptr)
{
	CUDPSocket::startup();
}

CDGIdGateway::~CDGIdGateway()
{
	CUDPSocket::shutdown();
}

int CDGIdGateway::run()
{
	bool ret = m_conf.read();
	if (!ret) {
		::fprintf(stderr, "DGIdGateway: cannot read the .ini file\n");
		return 1;
	}

	setlocale(LC_ALL, "C");

#if !defined(_WIN32) && !defined(_WIN64)
	bool m_daemon = m_conf.getDaemon();
	if (m_daemon) {
		// Create new process
		pid_t pid = ::fork();
		if (pid == -1) {
			::fprintf(stderr, "Couldn't fork() , exiting\n");
			return -1;
		}
		else if (pid != 0) {
			exit(EXIT_SUCCESS);
		}

		// Create new session and process group
		if (::setsid() == -1) {
			::fprintf(stderr, "Couldn't setsid(), exiting\n");
			return -1;
		}

		// Set the working directory to the root directory
		if (::chdir("/") == -1) {
			::fprintf(stderr, "Couldn't cd /, exiting\n");
			return -1;
		}

		// If we are currently root...
		if (getuid() == 0) {
			struct passwd* user = ::getpwnam("mmdvm");
			if (user == nullptr) {
				::fprintf(stderr, "Could not get the mmdvm user, exiting\n");
				return -1;
			}

			uid_t mmdvm_uid = user->pw_uid;
			gid_t mmdvm_gid = user->pw_gid;

			// Set user and group ID's to mmdvm:mmdvm
			if (setgid(mmdvm_gid) != 0) {
				::fprintf(stderr, "Could not set mmdvm GID, exiting\n");
				return -1;
			}

			if (setuid(mmdvm_uid) != 0) {
				::fprintf(stderr, "Could not set mmdvm UID, exiting\n");
				return -1;
			}

			// Double check it worked (AKA Paranoia) 
			if (setuid(0) != -1) {
				::fprintf(stderr, "It's possible to regain root - something is wrong!, exiting\n");
				return -1;
			}
		}
	}
#endif

#if !defined(_WIN32) && !defined(_WIN64)
	if (m_daemon) {
		::close(STDIN_FILENO);
		::close(STDOUT_FILENO);
		::close(STDERR_FILENO);
	}
#endif
	::LogInitialise(m_conf.getLogDisplayLevel(), m_conf.getLogMQTTLevel());

	std::vector<std::pair<std::string, void (*)(const unsigned char*, unsigned int)>> subscriptions;
	m_mqtt = new CMQTTConnection(m_conf.getMQTTAddress(), m_conf.getMQTTPort(), m_conf.getMQTTName(), m_conf.getMQTTAuthEnabled(), m_conf.getMQTTUsername(), m_conf.getMQTTPassword(), subscriptions, m_conf.getMQTTKeepalive());
	ret = m_mqtt->open();
	if (!ret)
		delete m_mqtt;

	m_callsign = m_conf.getCallsign();
	m_suffix   = m_conf.getSuffix();

	sockaddr_storage rptAddr;
	unsigned int rptAddrLen;
	if (CUDPSocket::lookup(m_conf.getRptAddress(), m_conf.getRptPort(), rptAddr, rptAddrLen) != 0) {
		::LogError("Unable to resolve the address of the host");
		return 1;
	}

	bool debug            = m_conf.getDebug();
	std::string myAddress = m_conf.getMyAddress();
	unsigned short myPort   = m_conf.getMyPort();

	CYSFNetwork rptNetwork(myAddress, myPort, "MMDVM", rptAddr, rptAddrLen, m_callsign, debug);
	ret = rptNetwork.open();
	if (!ret) {
		::LogError("Cannot open the repeater network port");
		return 1;
	}

	rptNetwork.link();

	std::string fileName = m_conf.getYSFNetHosts();
	CYSFReflectors* reflectors = new CYSFReflectors(fileName);
	reflectors->load();

	CIMRSNetwork* imrs = new CIMRSNetwork;
	ret = imrs->open();
	if (!ret) {
		delete imrs;
		imrs = nullptr;
	}

	unsigned int currentDGId = UNSET_DGID;
	// The network carrying the current DG-ID: its own, or the YSF Gateway
	// on DG-ID 0 for a DG-ID it falls back to
	unsigned int currentNet = UNSET_DGID;
	bool fromRF = false;

	CDGIdNetwork* dgIdNetwork[100U];
	for (unsigned int i = 0U; i < 100U; i++)
		dgIdNetwork[i] = nullptr; 

	std::vector<DGIdData*> dgIdData = m_conf.getDGIdData();
	for (const auto& it1 : dgIdData) {
		unsigned int dgid        = it1->m_dgId;
		if (dgid >= 100U)
			continue;

		std::string type         = it1->m_type;
		bool statc               = it1->m_static;
		unsigned int rfHangTime  = it1->m_rfHangTime;
		unsigned int netHangTime = it1->m_netHangTime;
		bool debug               = it1->m_debug;
		
		if (type == "FCS") {
			std::string name         = it1->m_name;
			unsigned short local     = it1->m_local;
			unsigned int txFrequency = m_conf.getTxFrequency();
			unsigned int rxFrequency = m_conf.getRxFrequency();
			std::string locator      = calculateLocator();
			unsigned int id          = m_conf.getId();

			dgIdNetwork[dgid] = new CFCSNetwork(name, local, m_callsign, rxFrequency, txFrequency, locator, id, statc, debug);
			dgIdNetwork[dgid]->m_modes       = DT_VD_MODE1 | DT_VD_MODE2 | DT_VOICE_FR_MODE | DT_DATA_FR_MODE;
			dgIdNetwork[dgid]->m_static      = statc;
			dgIdNetwork[dgid]->m_rfHangTime  = rfHangTime;
			dgIdNetwork[dgid]->m_netHangTime = netHangTime;
			dgIdNetwork[dgid]->m_protocol    = "fcs";

			LogMessage("Added FCS:%s to DG-ID %u%s", name.c_str(), dgid, statc ? " (Static)" : "");
		} else if (type == "YSF") {
			std::string name    = it1->m_name;
			unsigned int local  = it1->m_local;

			CYSFReflector* reflector = reflectors->findByName(name);
			if (reflector != nullptr) {
				dgIdNetwork[dgid] = new CYSFNetwork(local, *reflector, m_callsign, statc, debug);
				dgIdNetwork[dgid]->m_modes       = DT_VD_MODE1 | DT_VD_MODE2 | DT_VOICE_FR_MODE | DT_DATA_FR_MODE;
				dgIdNetwork[dgid]->m_static      = statc;
				dgIdNetwork[dgid]->m_rfHangTime  = rfHangTime;
				dgIdNetwork[dgid]->m_netHangTime = netHangTime;
				dgIdNetwork[dgid]->m_protocol    = "ysf";

				LogMessage("Added YSF:%s to DG-ID %u%s", name.c_str(), dgid, statc ? " (Static)" : "");
			} else {
				LogWarning("Unknown YSF reflector: %s", name.c_str());
			}
		} else if (type == "IMRS") {
			if (imrs != nullptr) {
				std::vector<IMRSDestination*> destinations = it1->m_destinations;
				std::vector<IMRSDest*> dests;
				std::string name = it1->m_name;

				for (const auto& it2 : destinations) {
					sockaddr_storage addr;
					unsigned int addrLen;
					if (CUDPSocket::lookup(it2->m_address, IMRS_PORT, addr, addrLen) == 0) {
						IMRSDest* dest = new IMRSDest;
						dest->m_dgId    = it2->m_dgId;
						dest->m_addr    = addr;
						dest->m_addrLen = addrLen;
						dests.push_back(dest);
					} else {
						LogWarning("Unable to resolve the address for %s", it2->m_address.c_str());
					}
				}

				imrs->addDGId(dgid, name, dests, debug);

				dgIdNetwork[dgid] = imrs;
				dgIdNetwork[dgid]->m_modes       = DT_VD_MODE1 | DT_VD_MODE2 | DT_VOICE_FR_MODE | DT_DATA_FR_MODE;
				dgIdNetwork[dgid]->m_static      = true;
				dgIdNetwork[dgid]->m_rfHangTime  = rfHangTime;
				dgIdNetwork[dgid]->m_netHangTime = netHangTime;
				dgIdNetwork[dgid]->m_protocol    = "imrs";

				LogMessage("Added IMRS:%s to DG-ID %u%s", name.c_str(), dgid, statc ? " (Static)" : "");
			}
		} else if (type == "Gateway") {
			unsigned short local = it1->m_local;

			sockaddr_storage addr;
			unsigned int     addrLen;
			if (CUDPSocket::lookup(it1->m_address, it1->m_port, addr, addrLen) == 0) {
				dgIdNetwork[dgid] = new CYSFNetwork(local, "YSFGateway", addr, addrLen, m_callsign, statc, debug);
				dgIdNetwork[dgid]->m_modes       = DT_VD_MODE1 | DT_VD_MODE2 | DT_VOICE_FR_MODE | DT_DATA_FR_MODE;
				dgIdNetwork[dgid]->m_static      = statc;
				dgIdNetwork[dgid]->m_rfHangTime  = rfHangTime;
				dgIdNetwork[dgid]->m_netHangTime = netHangTime;
				dgIdNetwork[dgid]->m_protocol    = "gateway";

				LogMessage("Added YSF Gateway to DG-ID %u%s", dgid, statc ? " (Static)" : "");
			} else {
				LogWarning("Unable to resolve the address for the YSF Gateway");
			}
		} else if (type == "Parrot") {
			unsigned short local = it1->m_local;

			sockaddr_storage addr;
			unsigned int     addrLen;
			if (CUDPSocket::lookup(it1->m_address, it1->m_port, addr, addrLen) == 0) {
				dgIdNetwork[dgid] = new CYSFNetwork(local, "PARROT", addr, addrLen, m_callsign, statc, debug);
				dgIdNetwork[dgid]->m_modes       = DT_VD_MODE1 | DT_VD_MODE2 | DT_VOICE_FR_MODE | DT_DATA_FR_MODE;
				dgIdNetwork[dgid]->m_static      = statc;
				dgIdNetwork[dgid]->m_rfHangTime  = rfHangTime;
				dgIdNetwork[dgid]->m_netHangTime = netHangTime;
				dgIdNetwork[dgid]->m_protocol    = "parrot";

				LogMessage("Added Parrot to DG-ID %u%s", dgid, statc ? " (Static)" : "");
			} else {
				LogWarning("Unable to resolve the address for the YSF Parrot");
			}
		} else if (type == "YSF2DMR") {
			unsigned short local = it1->m_local;

			sockaddr_storage addr;
			unsigned int     addrLen;
			if (CUDPSocket::lookup(it1->m_address, it1->m_port, addr, addrLen) == 0) {
				dgIdNetwork[dgid] = new CYSFNetwork(local, "YSF2DMR", addr, addrLen, m_callsign, statc, debug);
				dgIdNetwork[dgid]->m_modes       = DT_VD_MODE1 | DT_VD_MODE2;
				dgIdNetwork[dgid]->m_static      = statc;
				dgIdNetwork[dgid]->m_rfHangTime  = rfHangTime;
				dgIdNetwork[dgid]->m_netHangTime = netHangTime;
				dgIdNetwork[dgid]->m_protocol    = "ysf2dmr";

				LogMessage("Added YSF2DMR to DG-ID %u%s", dgid, statc ? " (Static)" : "");
			} else {
				LogWarning("Unable to resolve the address for YSF2DMR");
			}
		} else if (type == "YSF2NXDN") {
			unsigned short local = it1->m_local;

			sockaddr_storage addr;
			unsigned int     addrLen;
			if (CUDPSocket::lookup(it1->m_address, it1->m_port, addr, addrLen) == 0) {
				dgIdNetwork[dgid] = new CYSFNetwork(local, "YSF2NXDN", addr, addrLen, m_callsign, statc, debug);
				dgIdNetwork[dgid]->m_modes       = DT_VD_MODE1 | DT_VD_MODE2;
				dgIdNetwork[dgid]->m_static      = statc;
				dgIdNetwork[dgid]->m_rfHangTime  = rfHangTime;
				dgIdNetwork[dgid]->m_netHangTime = netHangTime;
				dgIdNetwork[dgid]->m_protocol    = "ysf2nxdn";

				LogMessage("Added YSF2NXDN to DG-ID %u%s", dgid, statc ? " (Static)" : "");
			} else {
				LogWarning("Unable to resolve the address for YSF2NXDN");
			}
		} else if (type == "YSF2P25") {
			unsigned short local = it1->m_local;

			sockaddr_storage addr;
			unsigned int     addrLen;
			if (CUDPSocket::lookup(it1->m_address, it1->m_port, addr, addrLen) == 0) {
				dgIdNetwork[dgid] = new CYSFNetwork(local, "YSF2P25", addr, addrLen, m_callsign, statc, debug);
				dgIdNetwork[dgid]->m_modes       = DT_VOICE_FR_MODE;
				dgIdNetwork[dgid]->m_static      = statc;
				dgIdNetwork[dgid]->m_rfHangTime  = rfHangTime;
				dgIdNetwork[dgid]->m_netHangTime = netHangTime;
				dgIdNetwork[dgid]->m_protocol    = "ysf2p25";

				LogMessage("Added YSF2P25 to DG-ID %u%s", dgid, statc ? " (Static)" : "");
			} else {
				LogWarning("Unable to resolve the address for YSF2P25");
			}
		}
		
		if (dgIdNetwork[dgid] != nullptr && dgIdNetwork[dgid] != imrs) {
			bool ret = dgIdNetwork[dgid]->open();
			if (!ret) {
				LogWarning("\tUnable to open connection");
				delete dgIdNetwork[dgid];
				dgIdNetwork[dgid] = nullptr;
			} else if (dgIdNetwork[dgid]->m_static) {
				LogMessage("\tLinking at startup");
				dgIdNetwork[dgid]->link();
				dgIdNetwork[dgid]->link();
				dgIdNetwork[dgid]->link();
			}
		}
	}

	createGPS();

	CTimer inactivityTimer(1000U);
	CTimer bleepTimer(1000U, 1U);

	CStopWatch stopWatch;
	stopWatch.start();

	LogInfo("DGIdGateway-%s is starting", VERSION);
 	LogInfo("Built %s %s (GitID #%.7s)", __TIME__, __DATE__, gitversion);

	writeJSONStatus("DGIdGateway is starting");

	DGID_STATUS state = DGID_STATUS::NOTLINKED;
	unsigned int nPips = 0U;
	// The unconfigured DG-ID already reported for this transmission: every
	// frame of it would otherwise report it again.
	unsigned int failedDGId = UNSET_DGID;

	// Sticky: a DG-ID keyed on the radio is held, with no hang time, until
	// another DG-ID with a network is keyed. One taken from the network
	// before any key-up still times out.
	bool sticky = m_conf.getSticky();
	bool held   = false;
	if (sticky)
		LogMessage("Sticky DG-IDs: the last DG-ID keyed stays in use");

	writeJSONUnlinked("startup");

	// A DG-ID the YSF Gateway on DG-ID 0 carries: 1 to 99, with no network
	// of its own
	auto viaGateway = [&dgIdNetwork](unsigned int dgId) {
		return dgId >= FALLBACK_DGID_FIRST && dgId <= FALLBACK_DGID_LAST && dgIdNetwork[dgId] == nullptr &&
			dgIdNetwork[0U] != nullptr && dgIdNetwork[0U]->m_protocol == "gateway";
	};

	while (!m_killed) {
		unsigned char buffer[200U];
		memset(buffer, 0U, 200U);

		if (rptNetwork.read(0U, buffer) > 0U) {
			CYSFFICH fich;
			bool valid = fich.decode(buffer + 35U);
			if (valid) {
				unsigned char dgId = fich.getDGId();

				if (dgId == WIRESX_DGID)
					dgId = 0U;

				if (currentDGId == UNSET_DGID) {
					// The network for this DG-ID: its own; else, for a DG-ID
					// the YSF Gateway takes, that. The FICH carries DG-IDs up
					// to 127 but only 0 to 99 have networks: one above (not
					// sent by radios) has none.
					unsigned int net = UNSET_DGID;
					if (dgId < 100U && dgIdNetwork[dgId] != nullptr)
						net = dgId;
					else if (viaGateway(dgId))
						net = 0U;

					if (net != UNSET_DGID && !dgIdNetwork[net]->m_static) {
						dgIdNetwork[net]->link();
						dgIdNetwork[net]->link();
						dgIdNetwork[net]->link();
					}

					if (net != UNSET_DGID) {
						std::string desc  = dgIdNetwork[net]->getDesc(net);
						std::string proto = dgIdNetwork[net]->m_protocol;
						if (net != dgId)
							LogMessage("DG-ID set to %u (%s:%s, via DG-ID %u) via RF", dgId, proto.c_str(), desc.c_str(), net);
						else
							LogMessage("DG-ID set to %u (%s:%s) via RF", dgId, proto.c_str(), desc.c_str());
						writeJSONLinking("user", dgId, proto, desc);
						currentDGId = dgId;
						currentNet  = net;
						state = DGID_STATUS::NOTLINKED;
					} else {
						if (dgId != failedDGId) {
							writeJSONFailed("user", dgId);
							LogMessage("DG-ID set to %u (None) via RF", dgId);
							failedDGId = dgId;
						}
						state = DGID_STATUS::NOTOPEN;
					}

					fromRF = true;
				} else if (currentNet == 0U && dgId != currentDGId && (dgId == 0U || viaGateway(dgId))) {
					// While the YSF Gateway on DG-ID 0 is in use (its hang
					// time, or a DG-ID it carries), a transmission on another
					// DG-ID it carries goes through it as that DG-ID
					std::string desc  = dgIdNetwork[0U]->getDesc(0U);
					std::string proto = dgIdNetwork[0U]->m_protocol;
					if (dgId != 0U)
						LogMessage("DG-ID set to %u (%s:%s, via DG-ID 0) via RF", dgId, proto.c_str(), desc.c_str());
					else
						LogMessage("DG-ID set to 0 (%s:%s) via RF", proto.c_str(), desc.c_str());
					writeJSONLinking("user", dgId, proto, desc);
					currentDGId = dgId;
					fromRF = true;
				} else if (currentNet == 0U && dgId != currentDGId && dgId >= FALLBACK_DGID_FIRST && dgId <= FALLBACK_DGID_LAST &&
					dgIdNetwork[dgId] != nullptr && dgIdNetwork[0U]->m_protocol == "gateway") {
					// A DG-ID from 1 to 99 with a network of its own, keyed
					// while the YSF Gateway is in use: its own network wins
					if (!dgIdNetwork[0U]->m_static) {
						dgIdNetwork[0U]->unlink();
						dgIdNetwork[0U]->unlink();
						dgIdNetwork[0U]->unlink();
					}
					if (!dgIdNetwork[dgId]->m_static) {
						dgIdNetwork[dgId]->link();
						dgIdNetwork[dgId]->link();
						dgIdNetwork[dgId]->link();
					}

					std::string desc  = dgIdNetwork[dgId]->getDesc(dgId);
					std::string proto = dgIdNetwork[dgId]->m_protocol;
					LogMessage("DG-ID set to %u (%s:%s) via RF", dgId, proto.c_str(), desc.c_str());
					writeJSONLinking("user", dgId, proto, desc);
					currentDGId = dgId;
					currentNet  = dgId;
					state = DGID_STATUS::NOTLINKED;
					fromRF = true;
				} else if (sticky && dgId != currentDGId) {
					// Sticky: another DG-ID keyed takes over at once, if it has
					// a network (its own, or the YSF Gateway's on DG-ID 0)
					unsigned int net = UNSET_DGID;
					if (dgId < 100U && dgIdNetwork[dgId] != nullptr)
						net = dgId;
					else if (viaGateway(dgId))
						net = 0U;

					if (net != UNSET_DGID) {
						if (net != currentNet) {
							if (currentNet != UNSET_DGID && dgIdNetwork[currentNet] != nullptr && !dgIdNetwork[currentNet]->m_static) {
								dgIdNetwork[currentNet]->unlink();
								dgIdNetwork[currentNet]->unlink();
								dgIdNetwork[currentNet]->unlink();
							}
							if (!dgIdNetwork[net]->m_static) {
								dgIdNetwork[net]->link();
								dgIdNetwork[net]->link();
								dgIdNetwork[net]->link();
							}
							state = DGID_STATUS::NOTLINKED;
						}

						std::string desc  = dgIdNetwork[net]->getDesc(net);
						std::string proto = dgIdNetwork[net]->m_protocol;
						if (net != dgId)
							LogMessage("DG-ID set to %u (%s:%s, via DG-ID %u) via RF", dgId, proto.c_str(), desc.c_str(), net);
						else
							LogMessage("DG-ID set to %u (%s:%s) via RF", dgId, proto.c_str(), desc.c_str());
						writeJSONLinking("user", dgId, proto, desc);
						currentDGId = dgId;
						currentNet  = net;
						fromRF = true;
					}
				}

				if (m_gps != nullptr)
					m_gps->data(buffer + 14U, buffer + 35U, fich);

				if (currentNet != UNSET_DGID && dgIdNetwork[currentNet] != nullptr) {
					// Only allow the wanted modes through
					unsigned char dt = fich.getDT();
					if ((dt == YSF_DT_VD_MODE1      && (dgIdNetwork[currentNet]->m_modes & DT_VD_MODE1) != 0U) ||
						(dt == YSF_DT_DATA_FR_MODE  && (dgIdNetwork[currentNet]->m_modes & DT_DATA_FR_MODE) != 0U) ||
						(dt == YSF_DT_VD_MODE2      && (dgIdNetwork[currentNet]->m_modes & DT_VD_MODE2) != 0U) ||
						(dt == YSF_DT_VOICE_FR_MODE && (dgIdNetwork[currentNet]->m_modes & DT_VOICE_FR_MODE) != 0U)) {
						// A DG-ID the YSF Gateway carries keeps its DG-ID: it is
						// what the system behind the gateway acts on
						unsigned char origDGId = fich.getDGId();
						if (origDGId != WIRESX_DGID && !(currentNet == 0U && viaGateway(origDGId))) {
							unsigned int newDGId = dgIdNetwork[currentNet]->getDGId();
							fich.setDGId(newDGId);
							fich.encode(buffer + 35U);
						}

						dgIdNetwork[currentNet]->write(currentNet, buffer);
					}

					if (sticky) {
						held = true;
						inactivityTimer.stop();
					} else {
						inactivityTimer.setTimeout(dgIdNetwork[currentNet]->m_rfHangTime);
						inactivityTimer.start();
					}
				}
			}

			if ((buffer[34U] & 0x01U) == 0x01U) {
				failedDGId = UNSET_DGID;
				if (m_gps != nullptr)
					m_gps->reset();
				if (nPips > 0U && fromRF)
					bleepTimer.start();
			}
		}

		for (unsigned int i = 0U; i < 100U; i++) {
			if (dgIdNetwork[i] != nullptr) {
				unsigned int len = dgIdNetwork[i]->read(i, buffer);
				// From the network carrying the DG-ID in use: replies to a
				// DG-ID sent through the YSF Gateway come back from it, on
				// its own DG-ID
				if (len > 0U && (i == currentNet || currentDGId == UNSET_DGID)) {
					CYSFFICH fich;
					bool valid = fich.decode(buffer + 35U);
					if (valid) {
						unsigned char dgId = fich.getDGId();
						if (dgId != WIRESX_DGID) {
							fich.setDGId(i);
							fich.encode(buffer + 35U);
						}

						rptNetwork.write(0U, buffer);

						if (!held) {
							inactivityTimer.setTimeout(dgIdNetwork[i]->m_netHangTime);
							inactivityTimer.start();
						}

						if (currentDGId == UNSET_DGID) {
							std::string desc  = dgIdNetwork[i]->getDesc(i);
							std::string proto = dgIdNetwork[i]->m_protocol;
							LogMessage("DG-ID set to %u (%s:%s) via Network", i, proto.c_str(), desc.c_str());
							writeJSONLinking("network", i, proto, desc);
							currentDGId = i;
							currentNet  = i;
							state = DGID_STATUS::LINKED;
							fromRF = false;
						}
					}
				}
			}
		}

		unsigned int ms = stopWatch.elapsed();
		stopWatch.start();

		rptNetwork.clock(ms);

		for (unsigned int i = 0U; i < 100U; i++) {
			if (dgIdNetwork[i] != nullptr)
				dgIdNetwork[i]->clock(ms);
		}

		if (m_writer != nullptr)
			m_writer->clock(ms);

		inactivityTimer.clock(ms);
		if (inactivityTimer.isRunning() && inactivityTimer.hasExpired()) {
			if (currentDGId != UNSET_DGID) {
				// Every timeout is reported, a static DG-ID's too: its
				// network stays linked, but the DG-ID is no longer the one
				// in use.
				writeJSONUnlinked("timer");

				if (dgIdNetwork[currentNet] != nullptr && !dgIdNetwork[currentNet]->m_static) {
					dgIdNetwork[currentNet]->unlink();
					dgIdNetwork[currentNet]->unlink();
					dgIdNetwork[currentNet]->unlink();
				}
			}

			LogMessage("DG-ID set to None via timeout");

			state = DGID_STATUS::NOTLINKED;
			currentDGId = UNSET_DGID;
			currentNet  = UNSET_DGID;
			inactivityTimer.stop();

			if (fromRF) {
				sendPips(2U);
				fromRF = false;
			}
		}

		bleepTimer.clock(ms);
		if (bleepTimer.isRunning() && bleepTimer.hasExpired()) {
			sendPips(nPips);
			bleepTimer.stop();
			nPips = 0U;
		}

		if (currentNet != UNSET_DGID && dgIdNetwork[currentNet] != nullptr) {
			DGID_STATUS netState = dgIdNetwork[currentNet]->getStatus();
			bool statc = dgIdNetwork[currentNet]->m_static;
			if (fromRF && state != DGID_STATUS::LINKED && netState != DGID_STATUS::LINKED && statc)
				nPips = 3U;
			else if (fromRF && state != DGID_STATUS::LINKED && netState == DGID_STATUS::LINKED)
				nPips = 1U;
			else if (fromRF && state == DGID_STATUS::LINKED && netState != DGID_STATUS::LINKED)
				nPips = 3U;
			state = netState;
		} else {
			if (fromRF && state != DGID_STATUS::NOTLINKED)
				nPips = 2U;
			state = DGID_STATUS::NOTLINKED;
		}

		if (ms < 5U)
			CThread::sleep(5U);
	}

	LogInfo("DGIdGateway is stopping");
	writeJSONStatus("DGIdGateway is stopping");

	rptNetwork.unlink();
	rptNetwork.close();

	if (m_gps != nullptr) {
		m_writer->close();
		delete m_writer;
		delete m_gps;
	}

	for (unsigned int i = 0U; i < 100U; i++) {
		if (dgIdNetwork[i] != nullptr && dgIdNetwork[i] != imrs) {
			dgIdNetwork[i]->unlink();
			dgIdNetwork[i]->unlink();
			dgIdNetwork[i]->unlink();
			dgIdNetwork[i]->close();
			delete dgIdNetwork[i];
		}
	}

	if (imrs != nullptr) {
		imrs->close();
		delete imrs;
	}

	return 0;
}

void CDGIdGateway::createGPS()
{
	if (!m_conf.getAPRSEnabled())
		return;

	std::string suffix  = m_conf.getAPRSSuffix();
	bool debug          = m_conf.getDebug();

	m_writer = new CAPRSWriter(m_callsign, m_suffix, suffix, debug);

	unsigned int txFrequency = m_conf.getTxFrequency();
	unsigned int rxFrequency = m_conf.getRxFrequency();
	std::string desc         = m_conf.getAPRSDescription();
	std::string symbol  = m_conf.getAPRSSymbol();

	m_writer->setInfo(txFrequency, rxFrequency, desc, symbol);

	bool enabled = m_conf.getGPSDEnabled();
#if !defined(USE_GPSD)
	// Not built with gpsd: use the fixed position
	if (enabled) {
		LogWarning("GPSD is enabled but not compiled in, using the [Info] position");
		enabled = false;
	}
#endif
	if (enabled) {
		std::string address = m_conf.getGPSDAddress();
		std::string port    = m_conf.getGPSDPort();

		m_writer->setGPSDLocation(address, port);
	} else {
		float latitude  = m_conf.getLatitude();
		float longitude = m_conf.getLongitude();
		int height      = m_conf.getHeight();

		m_writer->setStaticLocation(latitude, longitude, height);
	}

	bool ret = m_writer->open();
	if (!ret) {
		delete m_writer;
		m_writer = nullptr;
		return;
	}

	m_gps = new CGPS(m_writer);
}

std::string CDGIdGateway::calculateLocator()
{
	std::string locator;

	float latitude  = m_conf.getLatitude();
	float longitude = m_conf.getLongitude();

	if (latitude < -90.0F || latitude > 90.0F)
		return "AA00AA";

	if (longitude < -360.0F || longitude > 360.0F)
		return "AA00AA";

	latitude += 90.0F;

	if (longitude > 180.0F)
		longitude -= 360.0F;

	if (longitude < -180.0F)
		longitude += 360.0F;

	longitude += 180.0F;

	float lon = ::floor(longitude / 20.0F);
	float lat = ::floor(latitude  / 10.0F);

	locator += 'A' + (unsigned int)lon;
	locator += 'A' + (unsigned int)lat;

	longitude -= lon * 20.0F;
	latitude  -= lat * 10.0F;

	lon = ::floor(longitude / 2.0F);
	lat = ::floor(latitude  / 1.0F);

	locator += '0' + (unsigned int)lon;
	locator += '0' + (unsigned int)lat;

	longitude -= lon * 2.0F;
	latitude  -= lat * 1.0F;

	lon = ::floor(longitude / (2.0F / 24.0F));
	lat = ::floor(latitude  / (1.0F / 24.0F));

	locator += 'A' + (unsigned int)lon;
	locator += 'A' + (unsigned int)lat;

	return locator;
}

void CDGIdGateway::sendPips(unsigned int n)
{
	if (n == 0U)
		return;

	bool bleep = m_conf.getBleep();
	if (bleep)
		LogMessage("*** %u bleep!", n);
}

void CDGIdGateway::writeJSONStatus(const std::string& status)
{
	nlohmann::json json;

	json["timestamp"] = CUtils::createTimestamp();
	json["message"]   = status;

	WriteJSON("status", json, false);
}

void CDGIdGateway::writeJSONLinking(const std::string& reason, unsigned int id, const std::string& protocol, const std::string& description)
{
	nlohmann::json json;

	json["timestamp"]   = CUtils::createTimestamp();
	json["action"]      = "linking";
	json["reason"]      = reason;
	json["dg-id"]       = int(id);
	json["protocol"]    = protocol;
	json["description"] = description;

	WriteJSON("link", json, true);
}

void CDGIdGateway::writeJSONUnlinked(const std::string& reason)
{
	nlohmann::json json;

	json["timestamp"] = CUtils::createTimestamp();
	json["action"]    = "unlinked";
	json["reason"]    = reason;

	WriteJSON("link", json, true);
}

// "failed" was already declared in schema.json's action enum but never
// actually published. The real bug this fixes: selecting an RF DG-ID
// that has no configured network mapping was previously reported as
// "unlinked" -- which is wrong, not just incomplete. Nothing was ever
// linked, so there's nothing to *un*link; this is a failed link attempt
// (the DG-ID equivalent of DMR's wrong password or P25's unresolved
// talkgroup -- a mistyped/unconfigured DG-ID is the likeliest real
// operator mistake here), and deserves its own distinct signal rather
// than being indistinguishable from a normal disconnect.
void CDGIdGateway::writeJSONFailed(const std::string& reason, unsigned int id)
{
	nlohmann::json json;

	json["timestamp"] = CUtils::createTimestamp();
	json["action"]    = "failed";
	json["reason"]    = reason;
	json["dg-id"]     = int(id);

	WriteJSON("link", json, true);
}
