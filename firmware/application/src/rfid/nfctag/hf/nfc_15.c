/* SPDX-License-Identifier: GPL-3.0-only */
/* ISO15693 / NFC-V tag emulation handler, ported from SecLabz/ChameleonUnleashed
 * nfc_15.c. Adapted to nieldk: update_field drops cuu's LF-combine (nieldk's
 * nfc_14a sets g_is_tag_emulating = field only), and nfc_tag_15_image_command
 * (HF15_SET/GET_IMAGE) is deferred -- it needs STATUS_BUSY, which nieldk lacks. */
#include "nfc_15.h"
#include "nfcv_radio.h"
#include "tag_persistence.h"
#include "fds_util.h"
#include "rfid_main.h"
#include "app_status.h"
#include "syssleep.h"
#include "lf_tag_em.h"
#include "app_util_platform.h"
#include <string.h>

static bool sensing, loaded, field_active;

static unsigned image_blocks(tag_specific_type_t type) {
    if (type == TAG_TYPE_SLIX_L) return NFCV_SLIX_L_BLOCKS;
    if (type == TAG_TYPE_SLIX) return NFCV_SLIX_BLOCKS;
    return 0;
}

static void update_field(bool present) {
    CRITICAL_REGION_ENTER();
    bool was_emulating = g_is_tag_emulating;
    g_is_tag_emulating = present;  /* nieldk: HF field only (matches nfc_14a) */
    if (present && (!field_active || !was_emulating)) sleep_timer_stop();
    else if (!present && field_active) sleep_timer_start(SLEEP_DELAY_MS_FIELD_NFC_LOST);
    field_active = present;
    CRITICAL_REGION_EXIT();
}

void nfc_tag_15_prepare_load(void) { loaded = false; }

int nfc_tag_15_load(tag_specific_type_t type, tag_data_buffer_t *buffer) {
    loaded = false;
    unsigned blocks = image_blocks(type);
    if (!blocks || buffer->length < NFCV_IMAGE_SIZE(blocks) ||
            !nfcv_session_configure(buffer->buffer, type == TAG_TYPE_SLIX_L)) return 0;
    nfcv_session_init();
    loaded = true;
    return NFCV_IMAGE_SIZE(blocks);
}

int nfc_tag_15_save(tag_specific_type_t type, tag_data_buffer_t *buffer) {
    unsigned blocks = image_blocks(type);
    if (!loaded || !blocks || buffer->length < NFCV_IMAGE_SIZE(blocks)) return 0;
    nfcv_session_save(buffer->buffer);
    return NFCV_IMAGE_SIZE(blocks);
}

bool nfc_tag_15_factory(uint8_t slot, tag_specific_type_t type) {
    unsigned blocks = image_blocks(type);
    if (!blocks) return false;
    uint8_t image[NFCV_IMAGE_MAX_SIZE] = {0xe0, 4, 3, 0, 3, 4, 5, 6};
    if (type == TAG_TYPE_SLIX) {
        image[2] = 1;
        image[3] = 0x10;
    }
    image[10] = 0x03;
    image[11] = 16;
    fds_slot_record_map_t map;
    get_fds_map_by_slot_sense_type_for_dump(slot, TAG_SENSE_HF, &map);
    return fds_write_sync(map.id, map.key, NFCV_IMAGE_SIZE(blocks), image);
}

void nfc_tag_15_sense_switch(bool enable) {
    if (enable == sensing) return;
    if (!enable) {
        nfcv_radio_stop();
        sensing = false;
        update_field(false);
        return;
    }
    if (loaded) sensing = nfcv_radio_start();
}

bool nfc_tag_15_active(void) { return sensing && loaded; }

void nfc_tag_15_poll(void) {
    if (!loaded) nfc_tag_15_sense_switch(false);
    if (!sensing) return;
    nfcv_radio_poll();
    update_field(nfcv_radio_field_present());
}

/* nfc_tag_15_image_command (HF15_SET/GET_IMAGE) deferred: cuu's version uses
 * STATUS_BUSY + get_buffer_by_tag_type, which this tree doesn't expose. The
 * emulated tag runs off its factory/slot image; a live image-swap command is a
 * follow-up. */
