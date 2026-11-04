#include "calibration_flash.h"
#include "stm32g4xx_hal.h"

#include <stdint.h>
#include <string.h>

extern uint8_t __calibration_start__[];
extern uint8_t __calibration_end__[];

static bool layout_valid(void)
{
    uintptr_t start = (uintptr_t)__calibration_start__;
    uintptr_t end = (uintptr_t)__calibration_end__;
    return start >= FLASH_BASE && end == FLASH_BASE + FLASH_SIZE &&
        end - start == 2U * FLASH_PAGE_SIZE && (start - FLASH_BASE) % FLASH_PAGE_SIZE == 0;
}

const void *calibration_flash_read(unsigned slot)
{
    if (slot >= 2 || !layout_valid()) return NULL;
    return __calibration_start__ + slot * FLASH_PAGE_SIZE;
}

bool calibration_flash_write(unsigned slot, const void *record, size_t size)
{
    const uint8_t *destination = calibration_flash_read(slot);
    if (destination == NULL || record == NULL || size < 8 || size > FLASH_PAGE_SIZE || size % 8 != 0) return false;

    FLASH_EraseInitTypeDef erase = {
        .TypeErase = FLASH_TYPEERASE_PAGES,
        .Banks = FLASH_BANK_1,
        .Page = ((uintptr_t)destination - FLASH_BASE) / FLASH_PAGE_SIZE,
        .NbPages = 1
    };
    uint32_t page_error;
    bool success = false;
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    if (HAL_FLASH_Unlock() == HAL_OK) {
        __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_ALL_ERRORS | FLASH_FLAG_EOP);
        if (HAL_FLASHEx_Erase(&erase, &page_error) == HAL_OK) {
            success = true;
            // The commit doubleword is last: an interrupted write is never valid.
            for (size_t offset = 0; offset < size; offset += 8) {
                uint64_t word;
                memcpy(&word, (const uint8_t *)record + offset, sizeof(word));
                if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, (uint32_t)(uintptr_t)(destination + offset), word) != HAL_OK) {
                    success = false;
                    break;
                }
            }
        }
        HAL_FLASH_Lock();
    }
    __set_PRIMASK(primask);
    return success;
}
