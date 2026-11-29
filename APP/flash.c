#include "flash.h"

#define STM32F103_FLASH_BASE      0x08000000U
#define STM32F103_PAGE_SIZE       0x00000800U       /* FLASH Page Size, 2 KBytes */

/**
 * @brief Helper to map flash memory address to STM32F103 Sector number.
 */
uint32_t GetPage(uint32_t Addr)
{
  return (Addr - STM32F103_FLASH_BASE) / STM32F103_PAGE_SIZE;;
}


/* ── Sector / Page Size ─────────────────────────────────────────────────── */

uint32_t syn_port_flash_sector_size(uint32_t addr)
{
    (void)addr;
    return STM32F103_PAGE_SIZE; /* 2048 bytes */
}


/**
 * @brief Write Flash using 32-bit Word Mode (FLASH_TYPEPROGRAM_WORD).
 */
SYN_Status syn_port_flash_write_word(uint32_t addr, const void *buf, size_t len)
{
    if (buf == NULL) return SYN_INVALID_PARAM;

    HAL_FLASH_Unlock();
    const uint8_t *data = (const uint8_t *)buf;
    size_t i = 0U;

    /* Write 32-bit word chunks */
    while (i + 4U <= len) {
        uint32_t word_val;
        memcpy(&word_val, &data[i], 4U);
        if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, addr + i, (uint64_t)word_val) != HAL_OK) {
            HAL_FLASH_Lock();
            return SYN_ERROR;
        }
        i += 4U;
    }

    /* Write trailing bytes */
    if (i < len) {
        uint32_t word_val = 0xFFFFFFFFU;
        memcpy(&word_val, &data[i], len - i);
        if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, addr + i, (uint64_t)word_val) != HAL_OK) {
            HAL_FLASH_Lock();
            return SYN_ERROR;
        }
    }

    HAL_FLASH_Lock();
    return SYN_OK;
}



/* ── Page Erase ─────────────────────────────────────────────────────────── */

SYN_Status syn_port_flash_erase(uint32_t addr)
{
    HAL_FLASH_Unlock();
	
    FLASH_EraseInitTypeDef erase_init;
    memset(&erase_init, 0, sizeof(erase_init));
	erase_init.Banks       = 1;
    erase_init.TypeErase   = FLASH_TYPEERASE_PAGES;
    erase_init.PageAddress = addr;
    erase_init.NbPages     = 1U;

    uint32_t page_error = 0U;
    HAL_StatusTypeDef status = HAL_FLASHEx_Erase(&erase_init, &page_error);

    HAL_FLASH_Lock();

    return (status == HAL_OK) ? SYN_OK : SYN_ERROR;
}



SYN_Status syn_port_flash_write(uint32_t addr, const void *buf, size_t len)
{
    return (syn_port_flash_write_word(addr, buf, len) == SYN_OK) ? SYN_OK : SYN_ERROR;
}


/* ── Flash Read ─────────────────────────────────────────────────────────── */

SYN_Status syn_port_flash_read(uint32_t addr, void *buf, size_t len)
{
    if (buf == NULL) return SYN_INVALID_PARAM;
    memcpy(buf, (const void *)(uintptr_t)addr, len);
    return SYN_OK;
}


/* ── 2. DTC Flash Persistence Data Structure & Handlers ────────────────────── */

/* DTC Flash Record Layout for persistent storage */
typedef struct {
    uint32_t dtc;     /* 24-bit DTC code */
    uint8_t status;   /* ISO 14229-1 DTCStatusByte */
    uint8_t severity; /* DTCSeverityByte */
} AppDTCRecord;

typedef struct {
    uint8_t count;
    AppDTCRecord records[SYN_UDS_MAX_DTCS];
} AppDTCStorage;

static SYN_ParamStore g_dtc_store;
static AppDTCStorage g_dtc_storage;

/**
 * @brief Save current UDS DTC statuses to STM32F767 Flash via wear-leveling store
 */
SYN_Status app_dtc_save_to_flash(SYN_UDS_Server *server)
{
    if (server == NULL) {
        return SYN_INVALID_PARAM;
    }

    g_dtc_storage.count = server->dtc_count;
    for (uint8_t i = 0U; i < server->dtc_count; i++) {
        g_dtc_storage.records[i].dtc = server->dtc_table[i].dtc;
        g_dtc_storage.records[i].status = server->dtc_table[i].status;
        g_dtc_storage.records[i].severity = server->dtc_table[i].severity;
    }

    return syn_param_save(&g_dtc_store, &g_dtc_storage);
}

/**
 * @brief Restore UDS DTC statuses from STM32F767 Flash
 */
SYN_Status app_dtc_load_from_flash(SYN_UDS_Server *server)
{
    if (server == NULL) {
        return SYN_INVALID_PARAM;
    }

    SYN_Status st = syn_param_load(&g_dtc_store, &g_dtc_storage);
    if (st != SYN_OK) {
        return st;
    }

    /* Restore matched DTC statuses from Flash record */
    for (uint8_t i = 0U; i < server->dtc_count; i++) {
        for (uint8_t j = 0U; j < g_dtc_storage.count; j++) {
            if (server->dtc_table[i].dtc == g_dtc_storage.records[j].dtc) {
                server->dtc_table[i].status = g_dtc_storage.records[j].status;
                server->dtc_table[i].severity = g_dtc_storage.records[j].severity;
                break;
            }
        }
    }

    return SYN_OK;
}

/**
 * @brief Initialize UDS DTC table & Flash persistence
 */
void syn_uds_set_dtc(SYN_UDS_Server *server)
{
    if (server == NULL) {
        return;
    }

    /* 1. Register 7 target DTCs for ClearDTC (0x14) & ReadDTCInformation (0x19) */
    syn_uds_register_dtc(server, 0x911717U, 0x09U, 0x00U); /* B111717: Battery voltage too high */
    syn_uds_register_dtc(server, 0x911716U, 0x09U, 0x00U); /* B111716: Battery voltage too low */
    syn_uds_register_dtc(server, 0xC13100U, 0x09U, 0x00U); /* U013100: Lost comm with EPS */
    syn_uds_register_dtc(server, 0xC10100U, 0x09U, 0x00U); /* U010100: Lost comm with TCU */
    syn_uds_register_dtc(server, 0xC12100U, 0x09U, 0x00U); /* U012100: Lost comm with ABS/ESP */
    syn_uds_register_dtc(server, 0xC12600U, 0x09U, 0x00U); /* U012600: Lost comm with SAS */
    syn_uds_register_dtc(server, 0xC12300U, 0x09U, 0x00U); /* U012300: Lost comm with YRS */

    /* 2. Initialize wear-leveling store on STM32C092 Flash Sector 40 (2 sectors) */
    uint32_t flash_sector_addr = 0x08000000U + 2048*100U;
    uint8_t sector_count = 2U;
    syn_param_init(&g_dtc_store, flash_sector_addr, sector_count, sizeof(AppDTCStorage));
    /* 3. Restore persisted DTC states if valid Flash record exists */
    if (app_dtc_load_from_flash(server) == SYN_OK) {
        printf("DTC states successfully restored from Flash!\n");
    } else {
        printf("No valid DTC record in Flash. Saving initial defaults...\n");
        app_dtc_save_to_flash(server);
    }	
}

/**
 * @brief Update DTC status dynamically and persist to STM32F767 Flash
 */
void app_update_dtc_status(SYN_UDS_Server *server, uint32_t dtc, uint8_t new_status)
{
    if (server == NULL) {
        return;
    }

    for (uint8_t i = 0U; i < server->dtc_count; i++) {
        if (server->dtc_table[i].dtc == (dtc & 0xFFFFFFU)) {
            server->dtc_table[i].status = new_status;
            app_dtc_save_to_flash(server);
            printf("DTC 0x%06X updated status to 0x%02X & saved to Flash\n", dtc, new_status);
            return;
        }
    }
}








/* ── STM32 Flash demo test ─ */
typedef struct {
	uint16_t brightness;
	int16_t  offset;
	uint8_t  mode;
} MyParams;
static SYN_ParamStore store;
static MyParams params;

#define FLASH_PARAM_START (STM32F103_FLASH_BASE + 10U * STM32F103_PAGE_SIZE) 

void stm32f103_flash_test(void)
{
    /* 1. Initialize with 2 pages (2 KB each = 4 KB total) */
    syn_param_init(&store, FLASH_PARAM_START, 2, sizeof(MyParams));

    /* 2. Load latest parameter record or defaults */
    syn_param_load(&store, &params);
    printf("Loaded -> brightness: %d, offset: %d, mode: %d\r\n",
           params.brightness, params.offset, params.mode);

    params.brightness++;
    params.offset++;
    params.mode++;

    /* 3. Save to next slot */
    SYN_Status status = syn_param_save(&store, &params);
    if (status == SYN_OK) {
        print_flash_status(&store);
    } else {
        printf("Save failed with status: %d\r\n", status);
    }
}




