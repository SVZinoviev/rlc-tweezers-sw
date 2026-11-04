#include "calibration_storage.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

#include "calibration_flash.h"

#define CALIBRATION_MAGIC 0x32434C52U
#define CALIBRATION_FORMAT 1U
#define CALIBRATION_COMMIT UINT64_C(0x43414C434F4D4D54)

struct calibration_record_s {
    uint32_t magic;
    uint32_t format;
    uint32_t sequence;
    uint32_t payload_size;
    struct calibration_data_s data;
    uint32_t crc;
    uint32_t reserved;
    uint64_t commit;
};

_Static_assert(offsetof(struct calibration_record_s, commit) % 8 == 0,
               "Flash commit must be aligned");
_Static_assert(sizeof(struct calibration_record_s) % 8 == 0,
               "Flash record must use doublewords");

static uint32_t crc32(const void* data, size_t size)
{
    const uint8_t* bytes = data;
    uint32_t crc = UINT32_MAX;
    while (size--) {
        crc ^= *bytes++;
        for (unsigned bit = 0; bit < 8; bit++) {
            crc = (crc >> 1) ^ (0xEDB88320U & (0U - (crc & 1U)));
        }
    }
    return ~crc;
}

static bool data_valid(const struct calibration_data_s* data)
{
    if (data->valid_mask & ~0x3FU) {
        return false;
    }

    for (unsigned i = 0; i < CALIBRATION_FREQUENCY_COUNT; i++) {
        const struct calibration_set_s* set = &data->sets[i];
        double opened = cabs(set->Zopened);
        double shorted = cabs(set->Zshorted);
        if (!isfinite(opened) || opened < 1e-6 || opened > 1e15 ||
            !isfinite(shorted) || shorted > 1e6 || !isfinite(set->phase_i) ||
            fabsf(set->phase_i) > 6.284F || !isfinite(set->phase_u) ||
            fabsf(set->phase_u) > 6.284F) {
            return false;
        }
    }
    return true;
}

static bool record_valid(const struct calibration_record_s* record)
{
    return record != NULL && record->magic == CALIBRATION_MAGIC &&
           record->format == CALIBRATION_FORMAT &&
           record->payload_size == sizeof(record->data) &&
           record->commit == CALIBRATION_COMMIT &&
           record->crc ==
               crc32(record, offsetof(struct calibration_record_s, crc)) &&
           data_valid(&record->data);
}

static int latest_slot(void)
{
    const struct calibration_record_s* a = calibration_flash_read(0);
    const struct calibration_record_s* b = calibration_flash_read(1);
    bool valid_a = record_valid(a);
    bool valid_b = record_valid(b);

    if (!valid_a) {
        return valid_b ? 1 : -1;
    }

    if (!valid_b) {
        return 0;
    }

    // Unsigned subtraction also handles sequence wraparound.
    uint32_t difference = b->sequence - a->sequence;
    return difference != 0 && difference < 0x80000000U ? 1 : 0;
}

void calibration_storage_defaults(struct calibration_data_s* data)
{
    memset(data, 0, sizeof(*data));
    for (unsigned i = 0; i < CALIBRATION_FREQUENCY_COUNT; i++) {
        data->sets[i].Zopened = 1e9;
    }
}

bool calibration_storage_load(struct calibration_data_s* data)
{
    int slot = latest_slot();
    if (slot < 0) {
        calibration_storage_defaults(data);
        return false;
    }

    const struct calibration_record_s* record =
        calibration_flash_read((unsigned)slot);

    memcpy(data, &record->data, sizeof(*data));
    
    return true;
}

bool calibration_storage_save(const struct calibration_data_s* data)
{
    if (!data_valid(data)) {
        return false;
    }
    int latest = latest_slot();
    const struct calibration_record_s* previous =
        latest < 0 ? NULL : calibration_flash_read((unsigned)latest);
    struct calibration_record_s record;
    
    memset(&record, 0, sizeof(record));
    
    record.magic = CALIBRATION_MAGIC;
    record.format = CALIBRATION_FORMAT;
    record.sequence = previous == NULL ? 1U : previous->sequence + 1U;
    record.payload_size = sizeof(record.data);
    
    memcpy(&record.data, data, sizeof(*data));
    record.crc = crc32(&record, offsetof(struct calibration_record_s, crc));
    record.commit = CALIBRATION_COMMIT;
    
    unsigned destination = latest == 0 ? 1U : 0U;
    if (!calibration_flash_write(destination, &record, sizeof(record))) {
        return false;
    }
    return record_valid(calibration_flash_read(destination)) &&
           memcmp(calibration_flash_read(destination), &record,
                  sizeof(record)) == 0;
}
