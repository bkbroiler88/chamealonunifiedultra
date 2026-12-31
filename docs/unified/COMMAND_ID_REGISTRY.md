# chameleon-unified — Canonical Command-ID Registry

> **GENERATED FILE — do not hand-edit.** Regenerate with
> `python -I docs/unified/tools/registry_gen.py` (see that script's header).
> The machine-readable source of truth is `COMMAND_ID_REGISTRY.json`.

- Generated: `2026-12-31T22:30:19Z`
- Authoritative source: nieldk/ChameleonUltra data_cmd.h (trunk)
- nieldk commands: **289** · cuu commands: **198** · registry entries: **305**

nieldk's numbering is authoritative. cuu commands are folded into free nieldk
ID space; where a cuu ID collided with a *different* nieldk command it was
renumbered (table below).

## Renumbers (cuu → unified)

| cuu symbol | cuu ID | unified ID | nieldk occupant at the cuu ID |
|---|---|---|---|
| `DATA_CMD_SLOT_SNAPSHOT` | 1043 | **1070** | DATA_CMD_GET_BATTERY_INFO_EX |
| `DATA_CMD_MF1_COLLECT_OBSERVATIONS` | 2023 | **2045** | DATA_CMD_HF14A_PASSIVE_RECV |
| `DATA_CMD_MF1_CAPTURE_SESSION` | 2026 | **2046** | DATA_CMD_HF14B_CTS_DUMP |
| `DATA_CMD_MF1_READ_SECTOR` | 2027 | **2047** | DATA_CMD_HF14B_4_READER_APDU |
| `DATA_CMD_MF1_DARKSIDE_STEP` | 2029 | **2048** | DATA_CMD_HF14B_4_EMRTD_BAC |
| `DATA_CMD_NFCA_WRITE_USER_UNIT` | 2030 | **2049** | DATA_CMD_HF14B_4_EMRTD_PACE |
| `DATA_CMD_MF1_MAGIC_PROBE` | 2032 | **2050** | DATA_CMD_HF14B_4_EMRTD_SM |
| `DATA_CMD_LF_T55XX` | 3033 | **3049** | DATA_CMD_LF_SEARCH |

## Dropped / superseded cuu commands

| cuu symbol | cuu ID | status | reason |
|---|---|---|---|
| `DATA_CMD_ST25TB_GET_SLOT_IMAGE` | 4310 | superseded | see ST25TB_SET_SLOT_IMAGE: superseded by nieldk 4053/4054. |
| `DATA_CMD_ST25TB_SET_SLOT_IMAGE` | 4311 | superseded | cuu 4310/4311 slot-image API; nieldk ST25TB_SET/GET_EMU_DATA 4053/4054 is the canonical emulation image -> cuu 4310/4311 NOT adopted. |

## Build profiles

- **`base`** — Shared trunk (RRG) + nieldk core. Always built.
- **`hf15`** — ISO15693 / NFC-V (cuu): inventory, block r/w, dump, security, SLIX, raw, images, live sniff. Makefile: ENABLE_HF15.
- **`iclass`** — iCLASS / Picopass reader (unified-new; neither fork has it). CSN read now; config/e-purse/auth/credential later. Rides the HF15 RC522-SDR transport. Makefile: ENABLE_ICLASS (requires ENABLE_HF15).
- **`st25tb_full`** — ST25TB block read/write + tear-off attack (cuu). Extends nieldk's existing read-only ST25TB_SCAN. Makefile: ENABLE_ST25TB_BLOCK, ST25TB_TEAROFF.
- **`mf1_autopwn`** — cuu's deep MIFARE Classic autopwn (darkside-step, magic-probe, collect/capture, read-sector, batch, inspect) + Type2. Makefile: ENABLE_MF1_AUTOPWN.
- **`nfc_sniff`** — Live HF14A/HF15 sniffing (cuu). Makefile: ENABLE_HF_SNIFF_LIVE.
- **`desfire_cuu`** — cuu's DESFire reader + image API (distinct from nieldk's 6012/6013 reader path). Evaluate overlap before enabling.
- **`lf_interactive`** — cuu's interactive LF/T55xx combined command. nieldk already has LF_T55XX_WRITE/READ 3016/3017.
- **`slot_ext`** — cuu slot snapshot. Makefile: ENABLE_SLOT_SNAPSHOT.
- **`web`** — cuu WEB_API/WEB_EVENT host bridge + Rust CLI + web app. DEFERRED (orthogonal to firmware capability).
- **`attack_radio`** — nieldk ESB/Logitech + Zigbee/802.15.4 standalone attacks (existing STANDALONE_* flags).
- **`emrtd`** — nieldk eMRTD BAC/PACE/SM (existing; HF14B_4_EMRTD_*).

### Build presets (first-draft; flash-ceiling-gated)

- **`hf-depth`**: base, hf15, st25tb_full, nfc_sniff, mf1_autopwn
- **`attack`**: base, attack_radio, mf1_autopwn
- **`everything-that-fits`**: base, hf15, st25tb_full, nfc_sniff, mf1_autopwn, emrtd
> Presets are first-draft. Final membership is gated by the nRF52840 flash ceiling and MUST be validated at compile/link time (Phase 0).

## Full command map

### device

| ID | symbol | origin | status | profile | notes |
|---|---|---|---|---|---|
| 1000 | `DATA_CMD_GET_APP_VERSION` | trunk | active | base |  |
| 1001 | `DATA_CMD_CHANGE_DEVICE_MODE` | trunk | active | base |  |
| 1002 | `DATA_CMD_GET_DEVICE_MODE` | trunk | active | base |  |
| 1003 | `DATA_CMD_SET_ACTIVE_SLOT` | trunk | active | base |  |
| 1004 | `DATA_CMD_SET_SLOT_TAG_TYPE` | trunk | active | base |  |
| 1005 | `DATA_CMD_SET_SLOT_DATA_DEFAULT` | trunk | active | base |  |
| 1006 | `DATA_CMD_SET_SLOT_ENABLE` | trunk | active | base |  |
| 1007 | `DATA_CMD_SET_SLOT_TAG_NICK` | trunk | active | base |  |
| 1008 | `DATA_CMD_GET_SLOT_TAG_NICK` | trunk | active | base |  |
| 1009 | `DATA_CMD_SLOT_DATA_CONFIG_SAVE` | trunk | active | base |  |
| 1010 | `DATA_CMD_ENTER_BOOTLOADER` | trunk | active | base |  |
| 1011 | `DATA_CMD_GET_DEVICE_CHIP_ID` | trunk | active | base |  |
| 1012 | `DATA_CMD_GET_DEVICE_ADDRESS` | trunk | active | base |  |
| 1013 | `DATA_CMD_SAVE_SETTINGS` | trunk | active | base |  |
| 1014 | `DATA_CMD_RESET_SETTINGS` | trunk | active | base |  |
| 1015 | `DATA_CMD_SET_ANIMATION_MODE` | trunk | active | base |  |
| 1016 | `DATA_CMD_GET_ANIMATION_MODE` | trunk | active | base |  |
| 1017 | `DATA_CMD_GET_GIT_VERSION` | trunk | active | base |  |
| 1018 | `DATA_CMD_GET_ACTIVE_SLOT` | trunk | active | base |  |
| 1019 | `DATA_CMD_GET_SLOT_INFO` | trunk | active | base |  |
| 1020 | `DATA_CMD_WIPE_FDS` | trunk | active | base |  |
| 1021 | `DATA_CMD_DELETE_SLOT_TAG_NICK` | trunk | active | base |  |
| 1023 | `DATA_CMD_GET_ENABLED_SLOTS` | trunk | active | base |  |
| 1024 | `DATA_CMD_DELETE_SLOT_SENSE_TYPE` | trunk | active | base |  |
| 1025 | `DATA_CMD_GET_BATTERY_INFO` | trunk | active | base |  |
| 1026 | `DATA_CMD_GET_BUTTON_PRESS_CONFIG` | trunk | active | base |  |
| 1027 | `DATA_CMD_SET_BUTTON_PRESS_CONFIG` | trunk | active | base |  |
| 1028 | `DATA_CMD_GET_LONG_BUTTON_PRESS_CONFIG` | trunk | active | base |  |
| 1029 | `DATA_CMD_SET_LONG_BUTTON_PRESS_CONFIG` | trunk | active | base |  |
| 1030 | `DATA_CMD_SET_BLE_PAIRING_KEY` | trunk | active | base |  |
| 1031 | `DATA_CMD_GET_BLE_PAIRING_KEY` | trunk | active | base |  |
| 1032 | `DATA_CMD_DELETE_ALL_BLE_BONDS` | trunk | active | base |  |
| 1033 | `DATA_CMD_GET_DEVICE_MODEL` | trunk | active | base |  |
| 1034 | `DATA_CMD_GET_DEVICE_SETTINGS` | trunk | active | base |  |
| 1035 | `DATA_CMD_GET_DEVICE_CAPABILITIES` | trunk | active | base |  |
| 1036 | `DATA_CMD_GET_BLE_PAIRING_ENABLE` | trunk | active | base |  |
| 1037 | `DATA_CMD_SET_BLE_PAIRING_ENABLE` | trunk | active | base |  |
| 1038 | `DATA_CMD_GET_ALL_SLOT_NICKS` | trunk | active | base |  |
| 1039 | `DATA_CMD_GET_SLEEP_TIMEOUT` | trunk | active | base |  |
| 1040 | `DATA_CMD_SET_SLEEP_TIMEOUT` | trunk | active | base |  |
| 1041 | `DATA_CMD_GET_LONG_PRESS_THRESHOLD` | cuu | planned | base | RRG original 1041; nieldk leaves 1041 RESERVED (not implemented). cuu kept it. Not a port target. |
| 1042 | `DATA_CMD_SET_LONG_PRESS_THRESHOLD` | cuu | planned | base | RRG original 1042; nieldk leaves 1042 RESERVED. cuu kept it. Not a port target. |
| 1043 | `DATA_CMD_GET_BATTERY_INFO_EX` | nieldk | active | base |  |
| 1046 | `DATA_CMD_GET_DFU_APP_VERSION` | nieldk | active | base |  |
| 1047 | `DATA_CMD_LOG_GET_STATUS` | nieldk | active | base |  |
| 1048 | `DATA_CMD_LOG_SET_LEVEL` | nieldk | active | base |  |
| 1049 | `DATA_CMD_LOG_READ` | nieldk | active | base |  |
| 1050 | `DATA_CMD_LOG_CLEAR` | nieldk | active | base |  |
| 1051 | `DATA_CMD_BL_STAGE_BEGIN` | nieldk | active | base |  |
| 1052 | `DATA_CMD_BL_STAGE_DATA` | nieldk | active | base |  |
| 1053 | `DATA_CMD_BL_STAGE_COMMIT` | nieldk | active | base |  |
| 1054 | `DATA_CMD_GET_DFU_SETTINGS_VERSION` | nieldk | active | base |  |
| 1055 | `DATA_CMD_SET_DFU_SETTINGS_VERSION` | nieldk | active | base |  |
| 1056 | `DATA_CMD_BL_STAGE_COMMIT_RAW` | nieldk | active | base |  |
| 1057 | `DATA_CMD_BL_INFO` | nieldk | active | base |  |
| 1058 | `DATA_CMD_FDS_LIST` | nieldk | active | base |  |
| 1059 | `DATA_CMD_FDS_READ` | nieldk | active | base |  |
| 1060 | `DATA_CMD_U2F_SET_ATTESTATION` | nieldk | active | base |  |
| 1061 | `DATA_CMD_GET_BOOTLOADER_VERSION` | nieldk | active | base |  |
| 1062 | `DATA_CMD_GET_FREE_MEMORY` | nieldk | active | base |  |
| 1063 | `DATA_CMD_GET_BLE_NAME` | nieldk | active | base |  |
| 1064 | `DATA_CMD_GET_LF_XTAL_TRIM` | nieldk | active | base |  |
| 1065 | `DATA_CMD_SET_LF_XTAL_TRIM` | nieldk | active | base |  |
| 1066 | `DATA_CMD_BLE_BENCH` | nieldk | active | base |  |
| 1067 | `DATA_CMD_ENTER_FLASHER` | nieldk | active | base |  |
| 1068 | `DATA_CMD_SET_BLE_NAME` | nieldk | active | base |  |
| 1069 | `DATA_CMD_RESET_DEVICE` | nieldk | active | base |  |
| 1070 | `DATA_CMD_SLOT_SNAPSHOT` | cuu | planned | slot_ext |  (was cuu 1043) |
| 1090 | `DATA_CMD_WEB_API` | cuu | planned | web |  |
| 1091 | `DATA_CMD_WEB_EVENT` | cuu | planned | web |  |

### hf_reader

| ID | symbol | origin | status | profile | notes |
|---|---|---|---|---|---|
| 2000 | `DATA_CMD_HF14A_SCAN` | trunk | active | base |  |
| 2001 | `DATA_CMD_MF1_DETECT_SUPPORT` | trunk | active | base |  |
| 2002 | `DATA_CMD_MF1_DETECT_PRNG` | trunk | active | base |  |
| 2003 | `DATA_CMD_MF1_STATIC_NESTED_ACQUIRE` | trunk | active | base |  |
| 2004 | `DATA_CMD_MF1_DARKSIDE_ACQUIRE` | trunk | active | base |  |
| 2005 | `DATA_CMD_MF1_DETECT_NT_DIST` | trunk | active | base |  |
| 2006 | `DATA_CMD_MF1_NESTED_ACQUIRE` | trunk | active | base |  |
| 2007 | `DATA_CMD_MF1_AUTH_ONE_KEY_BLOCK` | trunk | active | base |  |
| 2008 | `DATA_CMD_MF1_READ_ONE_BLOCK` | trunk | active | base |  |
| 2009 | `DATA_CMD_MF1_WRITE_ONE_BLOCK` | trunk | active | base |  |
| 2010 | `DATA_CMD_HF14A_RAW` | trunk | active | base |  |
| 2011 | `DATA_CMD_MF1_MANIPULATE_VALUE_BLOCK` | trunk | active | base |  |
| 2012 | `DATA_CMD_MF1_CHECK_KEYS_OF_SECTORS` | trunk | active | base |  |
| 2013 | `DATA_CMD_MF1_HARDNESTED_ACQUIRE` | trunk | active | base |  |
| 2014 | `DATA_CMD_MF1_ENC_NESTED_ACQUIRE` | trunk | active | base |  |
| 2015 | `DATA_CMD_MF1_CHECK_KEYS_ON_BLOCK` | trunk | active | base |  |
| 2016 | `DATA_CMD_HF14A_SCAN_KEEP` | trunk | active | base |  |
| 2017 | `DATA_CMD_HF14A_AUTH_TRACE` | trunk | active | base |  |
| 2018 | `DATA_CMD_MF0_ULC_AUTH` | trunk | active | base |  |
| 2019 | `DATA_CMD_MF0_ULC_READ` | trunk | active | base |  |
| 2020 | `DATA_CMD_HF14A_SNIFF` | trunk | active | base |  |
| 2021 | `DATA_CMD_MF0_ULC_WRITE` | trunk | active | base |  |
| 2022 | `DATA_CMD_MF0_ULC_SET_KEY` | trunk | active | base |  |
| 2023 | `DATA_CMD_HF14A_PASSIVE_RECV` | nieldk | active | base |  |
| 2024 | `DATA_CMD_HF14B_SCAN` | nieldk | active | base |  |
| 2025 | `DATA_CMD_ST25TB_SCAN` | nieldk | active | base |  |
| 2026 | `DATA_CMD_HF14B_CTS_DUMP` | nieldk | active | base |  |
| 2027 | `DATA_CMD_HF14B_4_READER_APDU` | nieldk | active | base |  |
| 2028 | `DATA_CMD_TYPE2_READ` | cuu | ported | mf1_autopwn |  |
| 2029 | `DATA_CMD_HF14B_4_EMRTD_BAC` | nieldk | active | base |  |
| 2030 | `DATA_CMD_HF14B_4_EMRTD_PACE` | nieldk | active | base |  |
| 2031 | `DATA_CMD_TYPE2_AUTH_READ` | cuu | ported | mf1_autopwn |  |
| 2032 | `DATA_CMD_HF14B_4_EMRTD_SM` | nieldk | active | base |  |
| 2033 | `DATA_CMD_MF1_UID_SET` | cuu | ported | mf1_autopwn |  |
| 2034 | `DATA_CMD_MF1_TRAILER_SET` | cuu | ported | mf1_autopwn |  |
| 2035 | `DATA_CMD_DESFIRE_READER` | cuu | planned | desfire_cuu |  |
| 2036 | `DATA_CMD_HF14A_SNIFF_LIVE` | cuu | planned | nfc_sniff |  |
| 2037 | `DATA_CMD_HF15_SNIFF_LIVE` | cuu | ported | hf15 | STAGED/INCOMPLETE: cuu chain lifted + wired behind ENABLE_HF_SNIFF_LIVE but does NOT build -- blocked on reconciling the ~48KB NFC-V capture workspace (cuu's rf_workspace shared-RAM union) against nieldk's buffers. HW-gated sub-project. |
| 2038 | `DATA_CMD_MF1_BLOCK0_SET` | cuu | ported | mf1_autopwn |  |
| 2039 | `DATA_CMD_MF1_MAINTENANCE` | cuu | ported | mf1_autopwn |  |
| 2040 | `DATA_CMD_MF1_INSPECT` | cuu | ported | mf1_autopwn |  |
| 2041 | `DATA_CMD_MF1_UID_SPECIAL` | cuu | ported | mf1_autopwn |  |
| 2042 | `DATA_CMD_MF1_BATCH` | cuu | ported | mf1_autopwn |  |
| 2044 | `DATA_CMD_MF1_COLLECT_CANCELLABLE` | cuu | planned | mf1_autopwn |  |
| 2045 | `DATA_CMD_MF1_COLLECT_OBSERVATIONS` | cuu | planned | mf1_autopwn |  (was cuu 2023) |
| 2046 | `DATA_CMD_MF1_CAPTURE_SESSION` | cuu | planned | mf1_autopwn |  (was cuu 2026) |
| 2047 | `DATA_CMD_MF1_READ_SECTOR` | cuu | ported | mf1_autopwn |  (was cuu 2027) |
| 2048 | `DATA_CMD_MF1_DARKSIDE_STEP` | cuu | planned | mf1_autopwn |  (was cuu 2029) |
| 2049 | `DATA_CMD_NFCA_WRITE_USER_UNIT` | cuu | ported | mf1_autopwn |  (was cuu 2030) |
| 2050 | `DATA_CMD_MF1_MAGIC_PROBE` | cuu | ported | mf1_autopwn |  (was cuu 2032) |
| 2100 | `DATA_CMD_HF14A_SET_FIELD_ON` | trunk | active | base |  |
| 2101 | `DATA_CMD_HF14A_SET_FIELD_OFF` | trunk | active | base |  |
| 2200 | `DATA_CMD_HF14A_GET_CONFIG` | trunk | active | base |  |
| 2201 | `DATA_CMD_HF14A_SET_CONFIG` | trunk | active | base |  |
| 2300 | `DATA_CMD_HF15_INVENTORY` | trunk | active | hf15 |  |
| 2301 | `DATA_CMD_HF15_GET_SYSTEM_INFO` | trunk | active | hf15 |  |
| 2302 | `DATA_CMD_HF15_READ_BLOCK` | trunk | active | hf15 |  |
| 2303 | `DATA_CMD_HF15_WRITE_BLOCK` | nieldk | active | hf15 |  |
| 2304 | `DATA_CMD_HF15_UNLOCK_PRIVACY` | nieldk | active | hf15 |  |
| 2305 | `DATA_CMD_ST25TB_INFO` | cuu | ported | st25tb_full |  |
| 2306 | `DATA_CMD_ST25TB_READ_BLOCK` | cuu | ported | st25tb_full |  |
| 2307 | `DATA_CMD_ST25TB_DUMP` | cuu | ported | st25tb_full |  |
| 2308 | `DATA_CMD_HF15_DUMP` | trunk | active | hf15 |  |
| 2309 | `DATA_CMD_HF15_SECURITY` | trunk | active | hf15 |  |
| 2310 | `DATA_CMD_ST25TB_TEAROFF` | cuu | ported | st25tb_full |  |
| 2311 | `DATA_CMD_ST25TB_WRITE_BLOCK` | cuu | ported | st25tb_full |  |
| 2312 | `DATA_CMD_SLIX_PRIVACY_SCAN` | cuu | ported | hf15 |  |
| 2314 | `DATA_CMD_HF15_RAW` | trunk | active | hf15 |  |
| 2315 | `DATA_CMD_ICLASS_READ_CSN` | nieldk | active | iclass |  |
| 2316 | `DATA_CMD_ICLASS_AUTH_READ` | nieldk | active | iclass |  |
| 2317 | `DATA_CMD_ICLASS_DECODE_WIEGAND` | nieldk | active | iclass |  |

### lf_reader

| ID | symbol | origin | status | profile | notes |
|---|---|---|---|---|---|
| 3000 | `DATA_CMD_EM410X_SCAN` | trunk | active | base |  |
| 3001 | `DATA_CMD_EM410X_WRITE_TO_T55XX` | trunk | active | base |  |
| 3002 | `DATA_CMD_HIDPROX_SCAN` | trunk | active | base |  |
| 3003 | `DATA_CMD_HIDPROX_WRITE_TO_T55XX` | trunk | active | base |  |
| 3004 | `DATA_CMD_VIKING_SCAN` | trunk | active | base |  |
| 3005 | `DATA_CMD_VIKING_WRITE_TO_T55XX` | trunk | active | base |  |
| 3006 | `DATA_CMD_EM410X_ELECTRA_WRITE_TO_T55XX` | trunk | active | base |  |
| 3007 | `DATA_CMD_GENERIC_READ` | trunk | active | base |  |
| 3008 | `DATA_CMD_CORR_GENERIC_READ` | trunk | active | base |  |
| 3009 | `DATA_CMD_ADC_GENERIC_READ` | trunk | active | base |  |
| 3010 | `DATA_CMD_IOPROX_SCAN` | trunk | active | base |  |
| 3011 | `DATA_CMD_IOPROX_WRITE_TO_T55XX` | trunk | active | base |  |
| 3012 | `DATA_CMD_IOPROX_DECODE_RAW` | trunk | active | base |  |
| 3013 | `DATA_CMD_IOPROX_COMPOSE_ID` | trunk | active | base |  |
| 3014 | `DATA_CMD_PAC_SCAN` | trunk | active | base |  |
| 3015 | `DATA_CMD_PAC_WRITE_TO_T55XX` | trunk | active | base |  |
| 3016 | `DATA_CMD_LF_T55XX_WRITE` | trunk | active | base |  |
| 3017 | `DATA_CMD_LF_T55XX_READ` | nieldk | active | base |  |
| 3018 | `DATA_CMD_IDTECK_WRITE_TO_T55XX` | trunk | active | base |  |
| 3019 | `DATA_CMD_JABLOTRON_SCAN` | trunk | active | base |  |
| 3020 | `DATA_CMD_JABLOTRON_WRITE_TO_T55XX` | trunk | active | base |  |
| 3021 | `DATA_CMD_PYRAMID_SCAN` | nieldk | active | base |  |
| 3022 | `DATA_CMD_PARADOX_SCAN` | nieldk | active | base |  |
| 3023 | `DATA_CMD_PARADOX_WRITE_TO_T55XX` | nieldk | active | base |  |
| 3024 | `DATA_CMD_FDXB_SCAN` | nieldk | active | base |  |
| 3025 | `DATA_CMD_FDXB_WRITE_TO_T55XX` | nieldk | active | base |  |
| 3026 | `DATA_CMD_INDALA_SCAN` | nieldk | active | base |  |
| 3027 | `DATA_CMD_INDALA_WRITE_TO_T55XX` | nieldk | active | base |  |
| 3030 | `DATA_CMD_EM4X05_SCAN` | trunk | active | base |  |
| 3031 | `DATA_CMD_LF_SNIFF` | trunk | active | base |  |
| 3032 | `DATA_CMD_EM4X05_READSNIFF` | trunk | active | base |  |
| 3033 | `DATA_CMD_LF_SEARCH` | nieldk | active | base |  |
| 3034 | `DATA_CMD_LF_HITAG2_READ` | nieldk | active | base |  |
| 3037 | `DATA_CMD_LOGIC_ARM` | nieldk | active | base |  |
| 3038 | `DATA_CMD_LOGIC_READ` | nieldk | active | base |  |
| 3039 | `DATA_CMD_LOGIC_STOP` | nieldk | active | base |  |
| 3040 | `DATA_CMD_LOGIC_SPI_READ` | nieldk | active | base |  |
| 3042 | `DATA_CMD_LF_XTAL_START` | nieldk | active | base |  |
| 3043 | `DATA_CMD_LF_XTAL_READ` | nieldk | active | base |  |
| 3044 | `DATA_CMD_LF_XTAL_STOP` | nieldk | active | base |  |
| 3045 | `DATA_CMD_LF_HITAG2_CRYPTO_READ` | nieldk | active | base |  |
| 3046 | `DATA_CMD_LF_HITAG2_RAW_CAPTURE` | nieldk | active | base |  |
| 3047 | `DATA_CMD_LF_HITAG2_CRACK` | nieldk | active | base |  |
| 3048 | `DATA_CMD_LF_HITAG2_GEN_NONCES` | nieldk | active | base |  |
| 3049 | `DATA_CMD_LF_T55XX` | cuu | planned | lf_interactive |  (was cuu 3033) |
| 3180 | `DATA_CMD_LF_IA_TRACE_READ` | nieldk | active | base |  |
| 3181 | `DATA_CMD_LF_IA_TRACE_CLEAR` | nieldk | active | base |  |
| 3182 | `DATA_CMD_LF_IA_ENV_ARM` | nieldk | active | base |  |
| 3183 | `DATA_CMD_LF_IA_ENV_READ` | nieldk | active | base |  |
| 3184 | `DATA_CMD_LF_IA_TUNING` | nieldk | active | base |  |

### hf_emulator

| ID | symbol | origin | status | profile | notes |
|---|---|---|---|---|---|
| 4000 | `DATA_CMD_MF1_WRITE_EMU_BLOCK_DATA` | trunk | active | base |  |
| 4001 | `DATA_CMD_HF14A_SET_ANTI_COLL_DATA` | trunk | active | base |  |
| 4004 | `DATA_CMD_MF1_SET_DETECTION_ENABLE` | trunk | active | base |  |
| 4005 | `DATA_CMD_MF1_GET_DETECTION_COUNT` | trunk | active | base |  |
| 4006 | `DATA_CMD_MF1_GET_DETECTION_LOG` | trunk | active | base |  |
| 4007 | `DATA_CMD_MF1_GET_DETECTION_ENABLE` | trunk | active | base |  |
| 4008 | `DATA_CMD_MF1_READ_EMU_BLOCK_DATA` | trunk | active | base |  |
| 4009 | `DATA_CMD_MF1_GET_EMULATOR_CONFIG` | trunk | active | base |  |
| 4010 | `DATA_CMD_MF1_GET_GEN1A_MODE` | trunk | active | base |  |
| 4011 | `DATA_CMD_MF1_SET_GEN1A_MODE` | trunk | active | base |  |
| 4012 | `DATA_CMD_MF1_GET_GEN2_MODE` | trunk | active | base |  |
| 4013 | `DATA_CMD_MF1_SET_GEN2_MODE` | trunk | active | base |  |
| 4014 | `DATA_CMD_MF1_GET_BLOCK_ANTI_COLL_MODE` | trunk | active | base |  |
| 4015 | `DATA_CMD_MF1_SET_BLOCK_ANTI_COLL_MODE` | trunk | active | base |  |
| 4016 | `DATA_CMD_MF1_GET_WRITE_MODE` | trunk | active | base |  |
| 4017 | `DATA_CMD_MF1_SET_WRITE_MODE` | trunk | active | base |  |
| 4018 | `DATA_CMD_HF14A_GET_ANTI_COLL_DATA` | trunk | active | base |  |
| 4019 | `DATA_CMD_MF0_NTAG_GET_UID_MAGIC_MODE` | trunk | active | base |  |
| 4020 | `DATA_CMD_MF0_NTAG_SET_UID_MAGIC_MODE` | trunk | active | base |  |
| 4021 | `DATA_CMD_MF0_NTAG_READ_EMU_PAGE_DATA` | trunk | active | base |  |
| 4022 | `DATA_CMD_MF0_NTAG_WRITE_EMU_PAGE_DATA` | trunk | active | base |  |
| 4023 | `DATA_CMD_MF0_NTAG_GET_VERSION_DATA` | trunk | active | base |  |
| 4024 | `DATA_CMD_MF0_NTAG_SET_VERSION_DATA` | trunk | active | base |  |
| 4025 | `DATA_CMD_MF0_NTAG_GET_SIGNATURE_DATA` | trunk | active | base |  |
| 4026 | `DATA_CMD_MF0_NTAG_SET_SIGNATURE_DATA` | trunk | active | base |  |
| 4027 | `DATA_CMD_MF0_NTAG_GET_COUNTER_DATA` | trunk | active | base |  |
| 4028 | `DATA_CMD_MF0_NTAG_SET_COUNTER_DATA` | trunk | active | base |  |
| 4029 | `DATA_CMD_MF0_NTAG_RESET_AUTH_CNT` | trunk | active | base |  |
| 4030 | `DATA_CMD_MF0_NTAG_GET_PAGE_COUNT` | trunk | active | base |  |
| 4031 | `DATA_CMD_MF0_NTAG_GET_WRITE_MODE` | trunk | active | base |  |
| 4032 | `DATA_CMD_MF0_NTAG_SET_WRITE_MODE` | trunk | active | base |  |
| 4033 | `DATA_CMD_MF0_NTAG_SET_DETECTION_ENABLE` | trunk | active | base |  |
| 4034 | `DATA_CMD_MF0_NTAG_GET_DETECTION_COUNT` | trunk | active | base |  |
| 4035 | `DATA_CMD_MF0_NTAG_GET_DETECTION_LOG` | trunk | active | base |  |
| 4036 | `DATA_CMD_MF0_NTAG_GET_DETECTION_ENABLE` | trunk | active | base |  |
| 4037 | `DATA_CMD_MF0_NTAG_GET_EMULATOR_CONFIG` | trunk | active | base |  |
| 4038 | `DATA_CMD_MF1_SET_FIELD_OFF_DO_RESET` | trunk | active | base |  |
| 4039 | `DATA_CMD_MF1_GET_FIELD_OFF_DO_RESET` | trunk | active | base |  |
| 4040 | `DATA_CMD_MF1_GET_PRNG_TYPE` | trunk | active | base |  |
| 4041 | `DATA_CMD_MF1_SET_PRNG_TYPE` | trunk | active | base |  |
| 4042 | `DATA_CMD_SEOS_READ_EMU_DATA` | trunk | active | base |  |
| 4043 | `DATA_CMD_SEOS_WRITE_EMU_DATA` | trunk | active | base |  |
| 4044 | `DATA_CMD_SEOS_WRITE_EMU_KEYS` | trunk | active | base |  |
| 4047 | `DATA_CMD_ST25TA_WRITE_NDEF` | nieldk | active | base |  |
| 4048 | `DATA_CMD_ST25TA_SET_CONFIG` | nieldk | active | base |  |
| 4049 | `DATA_CMD_MFPLUS_GET_INFO` | nieldk | active | base |  |
| 4050 | `DATA_CMD_MFPLUS_WRITE_PERSO` | nieldk | active | base |  |
| 4051 | `DATA_CMD_MF1_MAGIC_AUTH` | nieldk | active | base |  |
| 4052 | `DATA_CMD_MFPLUS_COMMIT_PERSO` | nieldk | active | base |  |
| 4053 | `DATA_CMD_ST25TB_SET_EMU_DATA` | nieldk | active | base |  |
| 4054 | `DATA_CMD_ST25TB_GET_EMU_DATA` | nieldk | active | base |  |
| 4055 | `DATA_CMD_ST25TA_GET_INFO` | nieldk | active | base |  |
| 4056 | `DATA_CMD_ST25TA_READ_NDEF` | nieldk | active | base |  |
| 4300 | `DATA_CMD_HF15_GET_IMAGE` | cuu | ported | hf15 |  |
| 4301 | `DATA_CMD_HF15_SET_IMAGE` | cuu | ported | hf15 |  |
| 4310 | `DATA_CMD_ST25TB_GET_SLOT_IMAGE` | cuu | superseded | base | see ST25TB_SET_SLOT_IMAGE: superseded by nieldk 4053/4054. |
| 4311 | `DATA_CMD_ST25TB_SET_SLOT_IMAGE` | cuu | superseded | base | cuu 4310/4311 slot-image API; nieldk ST25TB_SET/GET_EMU_DATA 4053/4054 is the canonical emulation image -> cuu 4310/4311 NOT adopted. |
| 4320 | `DATA_CMD_DESFIRE_GET_IMAGE` | cuu | planned | desfire_cuu |  |
| 4321 | `DATA_CMD_DESFIRE_SET_IMAGE` | cuu | planned | desfire_cuu |  |

### lf_emulator

| ID | symbol | origin | status | profile | notes |
|---|---|---|---|---|---|
| 5000 | `DATA_CMD_EM410X_SET_EMU_ID` | trunk | active | base |  |
| 5001 | `DATA_CMD_EM410X_GET_EMU_ID` | trunk | active | base |  |
| 5002 | `DATA_CMD_HIDPROX_SET_EMU_ID` | trunk | active | base |  |
| 5003 | `DATA_CMD_HIDPROX_GET_EMU_ID` | trunk | active | base |  |
| 5004 | `DATA_CMD_VIKING_SET_EMU_ID` | trunk | active | base |  |
| 5005 | `DATA_CMD_VIKING_GET_EMU_ID` | trunk | active | base |  |
| 5006 | `DATA_CMD_PAC_SET_EMU_ID` | trunk | active | base |  |
| 5007 | `DATA_CMD_PAC_GET_EMU_ID` | trunk | active | base |  |
| 5008 | `DATA_CMD_IOPROX_SET_EMU_ID` | trunk | active | base |  |
| 5009 | `DATA_CMD_IOPROX_GET_EMU_ID` | trunk | active | base |  |
| 5010 | `DATA_CMD_JABLOTRON_SET_EMU_ID` | trunk | active | base |  |
| 5011 | `DATA_CMD_JABLOTRON_GET_EMU_ID` | trunk | active | base |  |
| 5012 | `DATA_CMD_IDTECK_SET_EMU_ID` | trunk | active | base |  |
| 5013 | `DATA_CMD_IDTECK_GET_EMU_ID` | trunk | active | base |  |
| 5014 | `DATA_CMD_PARADOX_SET_EMU_ID` | nieldk | active | base |  |
| 5015 | `DATA_CMD_PARADOX_GET_EMU_ID` | nieldk | active | base |  |
| 5016 | `DATA_CMD_INDALA_SET_EMU_ID` | nieldk | active | base |  |
| 5017 | `DATA_CMD_INDALA_GET_EMU_ID` | nieldk | active | base |  |
| 5018 | `DATA_CMD_HITAG2_SET_EMU_ID` | nieldk | active | base |  |
| 5019 | `DATA_CMD_HITAG2_GET_EMU_ID` | nieldk | active | base |  |
| 5020 | `DATA_CMD_HITAG2_GET_NONCES` | nieldk | active | base |  |
| 5021 | `DATA_CMD_HITAG2_CLEAR_NONCES` | nieldk | active | base |  |
| 5022 | `DATA_CMD_FDXB_SET_EMU_ID` | nieldk | active | base |  |
| 5023 | `DATA_CMD_FDXB_GET_EMU_ID` | nieldk | active | base |  |

### iso14443_4

| ID | symbol | origin | status | profile | notes |
|---|---|---|---|---|---|
| 6000 | `DATA_CMD_HF14A_4_APDU_RECV` | trunk | active | base |  |
| 6001 | `DATA_CMD_HF14A_4_APDU_SEND` | trunk | active | base |  |
| 6002 | `DATA_CMD_HF14A_4_SET_ANTI_COLL` | trunk | active | base |  |
| 6003 | `DATA_CMD_HF14A_4_STATIC_RESP` | trunk | active | base |  |
| 6004 | `DATA_CMD_HF14A_4_READER_APDU` | trunk | active | base |  |
| 6005 | `DATA_CMD_HF14A_4_EMV_SCAN` | trunk | active | base |  |
| 6006 | `DATA_CMD_DESFIRE_SET_CREDENTIAL` | nieldk | active | base |  |
| 6007 | `DATA_CMD_DESFIRE_GET_CREDENTIAL` | nieldk | active | base |  |
| 6008 | `DATA_CMD_DESFIRE_GET_INFO` | nieldk | active | base |  |
| 6009 | `DATA_CMD_DESFIRE_FACTORY_BLANK` | nieldk | active | base |  |
| 6011 | `DATA_CMD_DESFIRE_GET_STATS` | nieldk | active | base |  |
| 6012 | `DATA_CMD_DESFIRE_READER_AUTH_ISO7816` | nieldk | active | base |  |
| 6013 | `DATA_CMD_DESFIRE_READER_GET_VERSION` | nieldk | active | base |  |
| 6014 | `DATA_CMD_HF14A_4_STATIC_RESP_INFO` | nieldk | active | base |  |
| 6015 | `DATA_CMD_HF14A_4_STATIC_RESP_DUMP` | nieldk | active | base |  |

### standalone

| ID | symbol | origin | status | profile | notes |
|---|---|---|---|---|---|
| 7000 | `DATA_CMD_STANDALONE_GET_MODE` | nieldk | active | base |  |
| 7001 | `DATA_CMD_STANDALONE_SET_MODE` | nieldk | active | base |  |
| 7002 | `DATA_CMD_STANDALONE_GET_CONFIG` | nieldk | active | base |  |
| 7003 | `DATA_CMD_STANDALONE_SET_CONFIG` | nieldk | active | base |  |
| 7004 | `DATA_CMD_STANDALONE_GET_RESULT` | nieldk | active | base |  |
| 7005 | `DATA_CMD_STANDALONE_CLEAR_RESULT` | nieldk | active | base |  |
| 7006 | `DATA_CMD_STANDALONE_TRIGGER` | nieldk | active | base |  |
| 7007 | `DATA_CMD_STANDALONE_GET_SIZES` | nieldk | active | base |  |
| 7008 | `DATA_CMD_STANDALONE_RELAY_DIAG` | nieldk | active | base |  |
| 7009 | `DATA_CMD_STANDALONE_DISARM` | nieldk | active | base |  |
| 7010 | `DATA_CMD_STANDALONE_CANARY_EVENT` | nieldk | active | base |  |
| 7011 | `DATA_CMD_STANDALONE_GET_AVAILABLE` | nieldk | active | base |  |
| 7012 | `DATA_CMD_STANDALONE_GET_RESULT_FOR` | nieldk | active | base |  |
| 7013 | `DATA_CMD_STANDALONE_CLEAR_RESULT_FOR` | nieldk | active | base |  |
| 7014 | `DATA_CMD_STANDALONE_GET_STATUS` | nieldk | active | base |  |
| 7015 | `DATA_CMD_STANDALONE_ESB_INJECT_LOAD` | nieldk | active | base |  |

