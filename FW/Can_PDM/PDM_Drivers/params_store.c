#include "params_store.h"
#include "fram.h"
#include <string.h>

/*
 * ============================================================================
 * COPY HEADER
 * ============================================================================
 */

#define STORE_MAGIC     0x534D5250u     //"PRMS"

typedef struct
{
    uint32_t magic;         //STORE_MAGIC
    uint16_t version;       //PARAMS_VERSION of the firmware that wrote the copy
    uint16_t length;        //sizeof(PdmParams_t) of that firmware
    uint32_t sequence;      //+1 at every save, the higher one is the newer copy
    uint32_t crc;           //CRC32 of the 'length' data bytes

} StoreHeader_t;            //16 bytes

//Each copy must fit in its 1 KB: checked by the compiler
_Static_assert(sizeof(StoreHeader_t) + sizeof(PdmParams_t) <= STORE_COPY_SIZE,
               "PdmParams_t does not fit in one FRAM copy");

static const uint16_t copyAddr[2] = { STORE_COPY_A_ADDR, STORE_COPY_B_ADDR };

static StoreSource_t source = STORE_SRC_FACTORY_ERROR;
static uint32_t sequence = 0;       //Sequence of the copy in use
static uint8_t newestCopy = 1;      //Copy in use (the next save goes into the other one)

//State and sequence of each copy, as found at start-up and after every save
static CopyState_t copyState[2] = { COPY_EMPTY, COPY_EMPTY };
static uint32_t copySequence[2] = { 0, 0 };

//Read buffer: static, so it does not use the stack of the calling task
static PdmParams_t readBuffer;


/*
 * ============================================================================
 * CRC32 (polynomial 0xEDB88320, same as the bootloader and BusWrench)
 * ============================================================================
 */
static uint32_t Store_Crc32(const uint8_t *data, uint32_t length)
{
    uint32_t crc = 0xFFFFFFFFu;

    for(uint32_t i = 0; i < length; i++)
    {
        crc ^= data[i];
        for(uint8_t bit = 0; bit < 8u; bit++)
        {
            crc = (crc & 1u) ? ((crc >> 1) ^ 0xEDB88320u) : (crc >> 1);
        }
    }

    return ~crc;
}

//true if the sequence a is newer than b (works also after the 32-bit wrap)
static bool Store_IsNewer(uint32_t a, uint32_t b)
{
    return (int32_t)(a - b) > 0;
}


/*
 * ============================================================================
 * Store_ReadCopy
 * ============================================================================
 *
 * Reads one copy into 'out'. Returns true if the copy is usable:
 *   - right magic, CRC of the data correct
 *   - written by this layout version or by an OLDER one
 *   - the values pass Params_Check()
 *
 * An older copy is shorter: the fields added later keep their factory
 * value (fields are only ever added at the end, see pdm_params.h).
 *
 * blank is set when the copy is still erased (new board).
 */
static bool Store_ReadCopy(uint8_t copy, PdmParams_t *out, StoreHeader_t *header, bool *blank)
{
    uint16_t addr = copyAddr[copy];

    *blank = false;

    if(FRAM_Read(addr, (uint8_t *)header, sizeof(StoreHeader_t)) != HAL_OK)
    {
        return false;
    }

    //A new FRAM is all 0x00 or all 0xFF: no magic at all
    if(header->magic != STORE_MAGIC)
    {
        *blank = (header->magic == 0x00000000u || header->magic == 0xFFFFFFFFu);
        return false;
    }

    if(header->version > PARAMS_VERSION ||                  //Written by a newer firmware
       header->length == 0u || header->length > sizeof(PdmParams_t))
    {
        return false;
    }

    //Factory values first, then the stored bytes on top
    Params_LoadFactory(out);

    if(FRAM_Read(addr + sizeof(StoreHeader_t), (uint8_t *)out, header->length) != HAL_OK)
    {
        return false;
    }

    if(Store_Crc32((const uint8_t *)out, header->length) != header->crc)
    {
        return false;
    }

    return Params_Check(out);
}


/*
 * ============================================================================
 * Store_Load
 * ============================================================================
 *
 * Called once in main(), before the scheduler. Always leaves valid values in
 * p: the newer valid copy, or the factory values.
 */
StoreSource_t Store_Load(PdmParams_t *p)
{
    StoreHeader_t header[2];
    bool valid[2];
    bool blank[2];

    valid[0] = Store_ReadCopy(0, p, &header[0], &blank[0]);             //Copy A straight into p
    valid[1] = Store_ReadCopy(1, &readBuffer, &header[1], &blank[1]);   //Copy B aside

    for(uint8_t i = 0; i < 2u; i++)
    {
        copyState[i] = valid[i] ? COPY_VALID : blank[i] ? COPY_EMPTY : COPY_DAMAGED;
        copySequence[i] = valid[i] ? header[i].sequence : 0u;
    }

    if(valid[0] && valid[1])
    {
        //Both good: the newer one wins
        if(Store_IsNewer(header[1].sequence, header[0].sequence))
        {
            memcpy(p, &readBuffer, sizeof(PdmParams_t));
            newestCopy = 1;
        }
        else
        {
            newestCopy = 0;
        }
    }
    else if(valid[0])
    {
        newestCopy = 0;
    }
    else if(valid[1])
    {
        memcpy(p, &readBuffer, sizeof(PdmParams_t));
        newestCopy = 1;
    }
    else
    {
        //Nothing usable: factory values (the FRAM is written only by a save)
        Params_LoadFactory(p);
        sequence = 0;
        newestCopy = 1;     //First save goes into copy A
        source = (blank[0] && blank[1]) ? STORE_SRC_FACTORY_EMPTY : STORE_SRC_FACTORY_ERROR;
        return source;
    }

    sequence = header[newestCopy].sequence;
    source = (newestCopy == 0) ? STORE_SRC_COPY_A : STORE_SRC_COPY_B;
    return source;
}


/*
 * ============================================================================
 * Store_Save
 * ============================================================================
 *
 * Writes p into the older copy, then reads it back and checks it.
 * Only the older copy is touched: if anything goes wrong, the copy in use is
 * still intact.
 *
 * Takes about 80 ms at 100 kHz. Call it from a task, never from an interrupt.
 */
bool Store_Save(const PdmParams_t *p)
{
    uint8_t copy = (uint8_t)(newestCopy ^ 1u);
    uint16_t addr = copyAddr[copy];
    StoreHeader_t header;
    StoreHeader_t check;
    bool blank;

    if(!Params_Check(p))
    {
        return false;
    }

    header.magic = STORE_MAGIC;
    header.version = PARAMS_VERSION;
    header.length = (uint16_t)sizeof(PdmParams_t);
    header.sequence = sequence + 1u;
    header.crc = Store_Crc32((const uint8_t *)p, sizeof(PdmParams_t));

    //From here the old content of this copy is being overwritten
    copyState[copy] = COPY_DAMAGED;
    copySequence[copy] = 0;

    //Data first, header last: a copy cut in the middle has an old or wrong header
    if(FRAM_Write(addr + sizeof(StoreHeader_t), (const uint8_t *)p, sizeof(PdmParams_t)) != HAL_OK)
    {
        return false;
    }

    if(FRAM_Write(addr, (const uint8_t *)&header, sizeof(StoreHeader_t)) != HAL_OK)
    {
        return false;
    }

    //Read back: the copy must be valid and identical to what we wanted to write
    if(!Store_ReadCopy(copy, &readBuffer, &check, &blank) ||
       check.sequence != header.sequence ||
       memcmp(&readBuffer, p, sizeof(PdmParams_t)) != 0)
    {
        return false;
    }

    copyState[copy] = COPY_VALID;
    copySequence[copy] = header.sequence;
    sequence = header.sequence;
    newestCopy = copy;
    source = (copy == 0) ? STORE_SRC_COPY_A : STORE_SRC_COPY_B;
    return true;
}


StoreSource_t Store_GetSource(void)
{
    return source;
}

uint32_t Store_GetSequence(void)
{
    return sequence;
}


/*
 * ============================================================================
 * Copy information (Details page of BusWrench)
 * ============================================================================
 */
void Store_GetCopyInfo(uint8_t copy, CopyState_t *state, uint32_t *seq)
{
    copy &= 1u;
    *state = copyState[copy];
    *seq = copySequence[copy];
}

uint8_t Store_GetCopyInUse(void)
{
    if(source == STORE_SRC_COPY_A) return 0;
    if(source == STORE_SRC_COPY_B) return 1;
    return 0xFF;
}


/*
 * ============================================================================
 * Store_Erase
 * ============================================================================
 *
 * Writes 0x00 over the whole FRAM: both copies become "empty", as on a new
 * board. The parameters in RAM do not change: the factory values are used
 * from the next start (BusWrench restarts the board right after).
 */
bool Store_Erase(void)
{
    static const uint8_t zeros[64] = { 0 };
    bool ok = true;

    for(uint16_t addr = 0; addr < FRAM_SIZE; addr += sizeof(zeros))
    {
        if(FRAM_Write(addr, zeros, sizeof(zeros)) != HAL_OK)
        {
            ok = false;
            break;
        }
    }

    copyState[0] = ok ? COPY_EMPTY : COPY_DAMAGED;
    copyState[1] = ok ? COPY_EMPTY : COPY_DAMAGED;
    copySequence[0] = 0;
    copySequence[1] = 0;
    sequence = 0;
    newestCopy = 1;                 //The next save goes into copy A
    source = ok ? STORE_SRC_FACTORY_EMPTY : STORE_SRC_FACTORY_ERROR;
    return ok;
}
