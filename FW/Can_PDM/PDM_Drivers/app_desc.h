#ifndef APP_DESC_H
#define APP_DESC_H

#include "boot_layout.h"    //AppDesc_t, APP_DESC_MAGIC, APP_PROJECT_NAME

/*
 * ============================================================================
 * FIRMWARE VERSION
 * ============================================================================
 *
 * Change it before every release, like PROJECT_VER on the CAN_GAUGE:
 *   major: big changes (a new protocol, a new board)
 *   minor: new functions (e.g. parameters in the FRAM)
 *   patch: only fixes, nothing new
 * BusWrench shows it, and compares it after an update to check that the new
 * firmware really started.
 */
#define FW_VERSION_MAJOR    1
#define FW_VERSION_MINOR    1
#define FW_VERSION_PATCH    0

/*
 * Node ID written in the identity card: 0 = "any PDM".
 * The same firmware file goes into PDM_1 and PDM_2: the real node of a board
 * is a parameter (pdmParams.nodeId), stored in its FRAM.
 *   PDM_1 -> 0x30 -> commands 0x630, answers 0x6B0, data 0x730
 *   PDM_2 -> 0x31 -> commands 0x631, answers 0x6B1, data 0x731
 */
#define APP_NODE_ANY        0

//The identity card itself (app_desc.c), placed at 0x08020200 by the linker
extern const AppDesc_t appDesc;

#endif
