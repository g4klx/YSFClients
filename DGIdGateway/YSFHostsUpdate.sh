#! /bin/bash

###############################################################################
#
# Copyright (C) 2025 by Jonathan Naylor G4KLX
#
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation; either version 2 of the License, or
# (at your option) any later version.
# 
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
# 
# You should have received a copy of the GNU General Public License
# along with this program; if not, write to the Free Software
# Foundation, Inc., 675 Mass Ave, Cambridge, MA 02139, USA.
#
###############################################################################
#
# Full path to the YSFHosts JSON file
#
YSFHOSTS=/path/to/YSFHosts.json

#
# DVRef (https://dvref.com/) asks who downloads its reflector list: your
# callsign, and an email address or web page where you can be reached. Left
# empty, the contact is your callsign's page on QRZ.com.
#
CALLSIGN=
CONTACT=

###############################################################################
#
# Do not edit below here
#
###############################################################################

# Check we are root
if [ "$(id -u)" != "0" ] 
then
	echo "This script must be run as root" 1>&2
	exit 1
fi

if [ -z "${CALLSIGN}" ]
then
	echo "Set CALLSIGN at the top of this script" 1>&2
	exit 1
fi

if [ -z "${CONTACT}" ]
then
	CONTACT=https://www.qrz.com/db/${CALLSIGN}
fi

# Download the YSFHosts.json file from DVRef, which allows one download every
# six hours. The current file is only replaced by a complete new one.
TMPFILE=$(mktemp) || exit 1

if curl --fail --silent -S -L -o ${TMPFILE} -A "DGIdGateway/1.0 (G4KLX)" \
	-H "X-DVRef-Callsign: ${CALLSIGN}" -H "X-DVRef-Contact: ${CONTACT}" \
	https://dvref.com/api/v2/ysf/reflectors/
then
	chmod 644 ${TMPFILE}
	mv -f ${TMPFILE} ${YSFHOSTS}
else
	rm -f ${TMPFILE}
	exit 1
fi

exit 0
