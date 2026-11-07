#define _GNU_SOURCE
#include "calibration.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>

#include "stm32g4xx_hal.h"
// Include the storage implementation to exercise corrupt headers and CRC-valid
// bad payloads.
#include "../src/app/calibration_storage.c"

__asm__(
    ".global __calibration_start__\n.set __calibration_start__, 0x0801f000\n"
    ".global __calibration_end__\n.set __calibration_end__, 0x08020000\n");

static unsigned irq_mask, locked = 1, erase_count, program_count;
static int fail_after_word = -1;
static bool fail_erase;

uint32_t __get_PRIMASK(void)
{
    return irq_mask;
}
void __disable_irq(void)
{
    irq_mask = 1;
}
void __set_PRIMASK(uint32_t mask)
{
    irq_mask = mask;
}
void mock_flash_clear_flags(uint32_t flags)
{
    (void)flags;
}
HAL_StatusTypeDef HAL_FLASH_Unlock(void)
{
    locked = 0;
    return HAL_OK;
}
HAL_StatusTypeDef HAL_FLASH_Lock(void)
{
    locked = 1;
    return HAL_OK;
}

HAL_StatusTypeDef HAL_FLASHEx_Erase(FLASH_EraseInitTypeDef* erase,
                                    uint32_t* error)
{
    assert(irq_mask && !locked);
    assert(erase->TypeErase == FLASH_TYPEERASE_PAGES &&
           erase->Banks == FLASH_BANK_1);
    assert(erase->NbPages == 1 && (erase->Page == 62 || erase->Page == 63));
    erase_count++;
    if (fail_erase) {
        return HAL_ERROR;
    }
    memset((void*)(uintptr_t)(FLASH_BASE + erase->Page * FLASH_PAGE_SIZE), 0xFF,
           FLASH_PAGE_SIZE);
    *error = UINT32_MAX;
    return HAL_OK;
}

HAL_StatusTypeDef HAL_FLASH_Program(uint32_t type, uint32_t address,
                                    uint64_t data)
{
    assert(irq_mask && !locked && type == FLASH_TYPEPROGRAM_DOUBLEWORD);
    assert(address >= 0x0801F000U && address + 8 <= 0x08020000U &&
           address % 8 == 0);
    if (fail_after_word == 0) {
        return HAL_ERROR;
    }
    if (fail_after_word > 0) {
        fail_after_word--;
    }
    uint64_t previous;
    memcpy(&previous, (void*)(uintptr_t)address, 8);
    assert(previous == UINT64_MAX);
    memcpy((void*)(uintptr_t)address, &data, 8);
    program_count++;
    return HAL_OK;
}

static void reset_storage(void)
{
    memset((void*)(uintptr_t)FLASH_BASE, 0xA5, FLASH_SIZE - 4096);
    memset((void*)(uintptr_t)0x0801F000U, 0xFF, 4096);
    irq_mask = 0;
    locked = 1;
    fail_after_word = -1;
    fail_erase = false;
}

static void check_protected_flash(void)
{
    const uint8_t* flash = (const uint8_t*)(uintptr_t)FLASH_BASE;
    for (unsigned i = 0; i < FLASH_SIZE - 4096; i++) {
        assert(flash[i] == 0xA5);
    }
    assert(locked && irq_mask == 0);
}

static void test_storage(void)
{
    struct calibration_data_s data, restored;
    reset_storage();
    assert(!calibration_storage_load(&restored));
    assert(restored.valid_mask == 0 && creal(restored.sets[0].Zopened) == 1e9);
    calibration_storage_defaults(&data);
    data.sets[0].Zopened = 1e8 - 2e7 * I;
    data.valid_mask = CALIBRATION_OPEN_VALID(0);
    assert(calibration_storage_save(&data));
    assert(calibration_storage_load(&restored));
    assert(memcmp(&data, &restored, sizeof(data)) == 0);
    uint8_t saved_pages[4096];
    memcpy(saved_pages, (void*)(uintptr_t)0x0801F000U, sizeof(saved_pages));

    struct calibration_data_s updated = data;
    updated.sets[1].Zshorted = 0.1 + 0.2 * I;
    updated.valid_mask |= CALIBRATION_CLOSED_VALID(1);
    // Simulate power loss at every possible doubleword in a replacement record.
    for (unsigned word = 0; word < sizeof(struct calibration_record_s) / 8;
         word++) {
        memcpy((void*)(uintptr_t)0x0801F000U, saved_pages, sizeof(saved_pages));
        fail_after_word = (int)word;
        assert(!calibration_storage_save(&updated));
        assert(calibration_storage_load(&restored));
        assert(memcmp(&restored, &data, sizeof(data)) == 0);
        check_protected_flash();
    }
    fail_after_word = -1;
    assert(calibration_storage_save(&updated));
    assert(calibration_storage_load(&restored));
    assert(memcmp(&updated, &restored, sizeof(updated)) == 0);
    assert(creal(restored.sets[0].Zopened) ==
           1e8);  // Closed calibration preserves open.

    struct calibration_record_s* latest = (void*)calibration_flash_read(1);
    latest->data.sets[1].Zshorted +=
        1;  // CRC mismatch: fall back to the older page.
    assert(calibration_storage_load(&restored));
    assert(memcmp(&restored, &data, sizeof(data)) == 0);
    latest->data.sets[1].Zshorted = NAN;
    latest->crc = crc32(latest, offsetof(struct calibration_record_s, crc));
    assert(calibration_storage_load(&restored));
    assert(memcmp(&restored, &data, sizeof(data)) ==
           0);  // Even CRC-valid NaNs are rejected.

    fail_erase = true;
    assert(!calibration_storage_save(&updated));
    assert(calibration_storage_load(&restored));
    assert(memcmp(&restored, &data, sizeof(data)) == 0);
    fail_erase = false;
    struct calibration_record_s* first = (void*)calibration_flash_read(0);
    first->sequence = UINT32_MAX;
    first->crc = crc32(first, offsetof(struct calibration_record_s, crc));
    assert(calibration_storage_save(&updated));
    assert(calibration_storage_load(&restored));
    assert(restored.valid_mask == updated.valid_mask);  // Sequence rollover.
    latest->magic = 0;
    first->commit = 0;
    assert(!calibration_storage_load(&restored));
    assert(restored.valid_mask == 0);
    assert(calibration_flash_read(2) == NULL);
    assert(!calibration_flash_write(2, &updated, sizeof(updated)));
    assert(!calibration_flash_write(0, &updated, 9));
    check_protected_flash();
}

static void test_workflow(enum calibration_mode mode)
{
    reset_storage();
    struct calibration_run_s run;
    struct calibration_data_s data, restored;
    calibration_storage_defaults(&data);
    calibration_start(&run, mode);
    for (unsigned frequency = 0; frequency < 3; frequency++) {
        assert(run.status.frequency_index == frequency && run.range == 3);
        assert(run.status.state == CALIBRATION_CHECKING);
        struct impedance_ui_comp_s ui = {
            .voltage = mode == CALIBRATION_OPEN ? 2e6 + 1e5 * I : 100 - 20 * I,
            .current = mode == CALIBRATION_OPEN ? 100 + 20 * I : 2e6 - 1e5 * I};
        for (unsigned iteration = 0;
             iteration < 100 && run.status.state != CALIBRATION_SAVING;
             iteration++) {
            double u = cabs(ui.voltage), i = cabs(ui.current);
            double gain = pow(
                10, mode == CALIBRATION_OPEN ? 3 - run.range : run.range - 3);
            calibration_observe(&run, &ui,
                                mode == CALIBRATION_OPEN ? u : u * gain,
                                mode == CALIBRATION_OPEN ? i * gain : i);
        }
        assert(run.status.state == CALIBRATION_SAVING);
        assert(run.status.completed == CALIBRATION_MEASUREMENTS_COUNT);
        assert(cabs(run.result - 1600 * ui.voltage / ui.current) < 1e-4);
        if (mode == CALIBRATION_OPEN) {
            data.sets[frequency].Zopened = run.result;
            data.valid_mask |= CALIBRATION_OPEN_VALID(frequency);
        } else {
            data.sets[frequency].Zshorted = run.result;
            data.valid_mask |= CALIBRATION_CLOSED_VALID(frequency);
        }
        assert(calibration_storage_save(&data));
        calibration_saved(&run, true);
    }
    assert(run.status.state == CALIBRATION_DONE &&
           !calibration_is_active(&run));
    assert(calibration_storage_load(&restored));
    assert(memcmp(&data, &restored, sizeof(data)) == 0);
    check_protected_flash();
}

static void test_invalid_signals_and_errors(void)
{
    struct calibration_run_s run;
    struct impedance_ui_comp_s wrong = {.voltage = 100, .current = 2e6};
    calibration_start(&run, CALIBRATION_OPEN);
    for (unsigned i = 0; i <= CALIBRATION_SETTLING_MEASUREMENTS; i++) {
        calibration_observe(&run, &wrong, 100, 2e6);
    }
    assert(run.status.state == CALIBRATION_BAD_CONNECTION);
    calibration_start(&run, CALIBRATION_CLOSED);
    wrong.voltage = 2e6;
    wrong.current = 10;
    for (unsigned i = 0; i <= CALIBRATION_SETTLING_MEASUREMENTS; i++) {
        calibration_observe(&run, &wrong, 2e6, 10);
    }
    assert(run.status.state == CALIBRATION_BAD_CONNECTION);
    calibration_start(&run, CALIBRATION_OPEN);
    wrong.voltage = NAN;
    for (unsigned i = 0; i <= CALIBRATION_SETTLING_MEASUREMENTS; i++) {
        calibration_observe(&run, &wrong, NAN, 10);
    }
    assert(run.status.state == CALIBRATION_BAD_CONNECTION);
    calibration_start(&run, CALIBRATION_CLOSED);
    run.status.state = CALIBRATION_SAVING;
    calibration_saved(&run, false);
    assert(run.status.state == CALIBRATION_STORAGE_ERROR);
    calibration_start(&run, CALIBRATION_OPEN);
    run.status.state = CALIBRATION_CANCELLED;
    calibration_observe(&run, &wrong, 0, 0);
    assert(run.status.state == CALIBRATION_CANCELLED);
}

int main(void)
{
    void* flash =
        mmap((void*)(uintptr_t)FLASH_BASE, FLASH_SIZE, PROT_READ | PROT_WRITE,
             MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0);
    assert(flash == (void*)(uintptr_t)FLASH_BASE);
    test_storage();
    test_workflow(CALIBRATION_OPEN);
    test_workflow(CALIBRATION_CLOSED);
    test_invalid_signals_and_errors();
    assert(munmap(flash, FLASH_SIZE) == 0);
    printf(
        "PASS: three-frequency open/closed workflow; CRC, numerical "
        "validation, interrupted writes, sequence rollover, and protected "
        "flash (%u erases, %u writes)\n",
        erase_count, program_count);
    return 0;
}
