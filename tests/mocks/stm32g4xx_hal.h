#pragma once
#include <stdint.h>
#define FLASH_BASE 0x08000000U
#define FLASH_SIZE (128U * 1024U)
#define FLASH_PAGE_SIZE 2048U
#define FLASH_TYPEERASE_PAGES 0U
#define FLASH_BANK_1 1U
#define FLASH_TYPEPROGRAM_DOUBLEWORD 0U
#define FLASH_FLAG_ALL_ERRORS 1U
#define FLASH_FLAG_EOP 2U
typedef enum { HAL_OK, HAL_ERROR } HAL_StatusTypeDef;
typedef struct {
    int unused;
} SPI_HandleTypeDef;
typedef struct {
    int unused;
} DAC_HandleTypeDef;
typedef struct {
    uint32_t TypeErase, Banks, Page, NbPages;
} FLASH_EraseInitTypeDef;
uint32_t __get_PRIMASK(void);
void __disable_irq(void);
void __set_PRIMASK(uint32_t value);
void mock_flash_clear_flags(uint32_t flags);
#define __HAL_FLASH_CLEAR_FLAG(flags) mock_flash_clear_flags(flags)
HAL_StatusTypeDef HAL_FLASH_Unlock(void);
HAL_StatusTypeDef HAL_FLASH_Lock(void);
HAL_StatusTypeDef HAL_FLASHEx_Erase(FLASH_EraseInitTypeDef* erase,
                                    uint32_t* error);
HAL_StatusTypeDef HAL_FLASH_Program(uint32_t type, uint32_t address,
                                    uint64_t data);
