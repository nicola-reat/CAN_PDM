#include "app_desc.h"

/*
 * ============================================================================
 * APPLICATION DESCRIPTOR - identity card of the PDM firmware
 * ============================================================================
 *
 * section(".app_desc"): the linker puts it in the section of the same name,
 *                       at 0x08020200 (STM32F446RETX_FLASH.ld).
 * used:                 the compiler keeps it even if no code reads it
 *                       (it is read by the bootloader, another program).
 *
 * The bootloader refuses a firmware file without this structure or with a
 * different project name. nodeId = 0: the file fits every PDM.
 *
 * __DATE__ and __TIME__ are filled in by the compiler when THIS file is
 * compiled: do a Clean before a release, so the date is the real one.
 */
__attribute__((section(".app_desc"), used))
const AppDesc_t appDesc =
{
    .magic     = APP_DESC_MAGIC,        //"This identity card is real"
    .fwMajor   = FW_VERSION_MAJOR,
    .fwMinor   = FW_VERSION_MINOR,
    .fwPatch   = FW_VERSION_PATCH,
    .nodeId    = APP_NODE_ANY,          //Same file for PDM_1 and PDM_2
    .project   = APP_PROJECT_NAME,      //"CAN_PDM"
    .buildDate = __DATE__,              //e.g. "Dec 17 2026"
    .buildTime = __TIME__,              //e.g. "16:40:12"
};
