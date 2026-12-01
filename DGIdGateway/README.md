The DG-ID Gateway interfaces the MMDVM Host to the YSF/FCS/IMRS networks using the DG-ID setting on your radio. It also gateways position information to aprs.fi if sent.

The file YSFHosts.txt holds information about the reflectors available.

## DG-IDs without a section, through the YSF Gateway

When DG-ID 0 is the YSF Gateway, a [DGId=0] section with Type=Gateway, a DG-ID from 1 to 99 with no section of its own in DGIdGateway.ini is sent through the YSF Gateway with its DG-ID unchanged, whether the gateway is idle or still in its hang time. The system the YSF Gateway is linked to receives the radio's DG-ID and can act on it: YCS servers, and some FCS servers, use DG-IDs throughout this range, and an XLX reflector uses 10 to 35 to select its module. Replies come back through the YSF Gateway on DG-ID 0.

- Without a [DGId=0] section, or with any other type on DG-ID 0 (YSF, FCS, IMRS, Parrot, a cross-mode bridge), DGIdGateway behaves as before: a DG-ID without a section of its own goes nowhere.
- Frames are only sent while DGIdGateway's link to the YSF Gateway is up, as for DG-ID 0 itself.
- A DG-ID from 1 to 99 that has its own section is a local DG-ID, and the local one wins: it always uses its own network, also during the YSF Gateway's hang time.
- DG-ID 127 (Wires-X) is DG-ID 0, as before. The FICH can carry DG-IDs 100 to 126, but radios do not send them, and they go nowhere.

## XLX module selection by DG-ID

XLX reflectors select their module by DG-ID: 10 is module A, 11 module B, and so on to 35 for module Z. These DG-IDs are fixed by XLXd and are not configurable. With the YSF Gateway linked to an XLX reflector, the DG-ID set on the radio selects the module, and replies come back as DG-ID 0, as XLX sends them. Linked to anything else, those DG-IDs go there as an ordinary call.

A DG-ID from 10 to 35 that has its own section uses that network, so the XLX module with the same DG-ID cannot be selected by DG-ID from this hotspot.
