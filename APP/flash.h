#ifndef __FLASH_H__
#define __FLASH_H__


#include "main.h"

#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "syntropic.h"
#include "syn_port_flash.h"


uint32_t GetPage(uint32_t Addr);

SYN_Status syn_port_flash_write_word(uint32_t addr, const void *buf, size_t len);


/**
 * @brief Erase a flash sector.
 *
 * @param addr  Start address of the sector (must be sector-aligned).
 * @return SYN_OK on success.
 */
SYN_Status syn_port_flash_erase(uint32_t addr);

/**
 * @brief Read from flash.
 *
 * @param addr  Source address in flash.
 * @param buf   Destination buffer.
 * @param len   Number of bytes to read.
 * @return SYN_OK on success.
 */
SYN_Status syn_port_flash_read(uint32_t addr, void *buf, size_t len);

/**
 * @brief Write to flash.
 *
 * Flash must be erased before writing (writes can only clear bits).
 * The implementation should handle any alignment requirements.
 *
 * @param addr  Destination address in flash.
 * @param buf   Source data.
 * @param len   Number of bytes to write.
 * @return SYN_OK on success.
 */
SYN_Status syn_port_flash_write(uint32_t addr, const void *buf, size_t len);

/**
 * @brief Get the sector size for the given address.
 *
 * @param addr  Address within the sector.
 * @return Sector size in bytes.
 */
uint32_t syn_port_flash_sector_size(uint32_t addr);


void syn_uds_set_dtc(SYN_UDS_Server *server);

SYN_Status app_dtc_save_to_flash(SYN_UDS_Server *server);

SYN_Status app_dtc_load_from_flash(SYN_UDS_Server *server);

void app_update_dtc_status(SYN_UDS_Server *server, uint32_t dtc, uint8_t new_status);

void stm32f103_flash_test(void);



#endif
