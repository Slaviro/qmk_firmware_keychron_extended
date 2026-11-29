OPT_DEFS += -DFACTORY_TEST_ENABLE -DAPDAPTIVE_NKRO_ENABLE -DVIA_INSECURE
OPT_DEFS += -DSTATE_NOTIFY_ENABLE

KEYCHRON_COMMON_DIR = $(TOP_DIR)/keyboards/keychron/common
SRC += \
    $(KEYCHRON_COMMON_DIR)/keychron_task.c \
    $(KEYCHRON_COMMON_DIR)/keychron_common.c \
    $(KEYCHRON_COMMON_DIR)/keychron_raw_hid.c \
    $(KEYCHRON_COMMON_DIR)/factory_test.c \
    $(KEYCHRON_COMMON_DIR)/backlit_indicator.c \
    $(KEYCHRON_COMMON_DIR)/eeconfig_kb.c \
    $(KEYCHRON_COMMON_DIR)/dfu_info.c \
    $(KEYCHRON_COMMON_DIR)/nkro.c \
	$(KEYCHRON_COMMON_DIR)/state_notify.c

VPATH += $(KEYCHRON_COMMON_DIR)

INFO_RULES_MK = $(shell $(QMK_BIN) generate-rules-mk --quiet --escape --keyboard $(KEYBOARD) --output $(INTERMEDIATE_OUTPUT)/src/info_rules.mk)
include $(INFO_RULES_MK)

ifeq ($(strip $(DEBOUNCE_TYPE)), custom)
include $(KEYCHRON_COMMON_DIR)/debounce/debounce.mk
endif

include $(KEYCHRON_COMMON_DIR)/language/language.mk
include $(KEYCHRON_COMMON_DIR)/snap_click/snap_click.mk

ifeq ($(strip $(RGB_MATRIX_ENABLE)), yes)
OPT_DEFS += -DRGB_MATRIX_BRIGHTNESS_TURN_OFF_VAL=48
ifeq ($(strip $(KEYCHRON_RGB_ENABLE)), yes)
include $(KEYCHRON_COMMON_DIR)/rgb/rgb.mk
endif
endif

ifeq ($(strip $(LED_MATRIX_ENABLE)), yes)
OPT_DEFS += -DLED_MATRIX_BRIGHTNESS_TURN_OFF_VAL=48
endif

ifeq ($(strip $(USB_REPORT_INTERVAL_ENABLE)), yes)
OPT_DEFS += -DUSB_REPORT_INTERVAL_ENABLE
SRC += $(KEYCHRON_COMMON_DIR)/usb_report_rate.c
endif

# Custom RGB Matrix effects (Ripple and Typing Heatmap Plus) work on any RGB Matrix board,
# with or without Keychron's Per-Key / Mixed RGB module (KEYCHRON_RGB_ENABLE).
ifeq ($(strip $(RIPPLE_ENABLE)), yes)
ifneq ($(strip $(RGB_MATRIX_ENABLE)), yes)
$(error RIPPLE_ENABLE = yes needs RGB_MATRIX_ENABLE = yes)
endif
RGB_MATRIX_CUSTOM_KB = yes
OPT_DEFS += -DRIPPLE_ENABLE
SRC += $(KEYCHRON_COMMON_DIR)/rgb/ripple.c
VPATH += $(KEYCHRON_COMMON_DIR)/rgb
KC_SETTINGS_ENABLE = yes
endif

ifeq ($(strip $(HEATMAP_PLUS_ENABLE)), yes)
ifneq ($(strip $(RGB_MATRIX_ENABLE)), yes)
$(error HEATMAP_PLUS_ENABLE = yes needs RGB_MATRIX_ENABLE = yes)
endif
RGB_MATRIX_CUSTOM_KB = yes
OPT_DEFS += -DHEATMAP_PLUS_ENABLE
SRC += $(KEYCHRON_COMMON_DIR)/rgb/typing_heatmap_plus.c
VPATH += $(KEYCHRON_COMMON_DIR)/rgb
KC_SETTINGS_ENABLE = yes
endif

# Backlight idle timeout for wired and wireless modes, see kc_settings.h.
ifeq ($(strip $(BACKLIGHT_TIMEOUT_ENABLE)), yes)
ifneq ($(strip $(RGB_MATRIX_ENABLE)), yes)
ifneq ($(strip $(LED_MATRIX_ENABLE)), yes)
$(error BACKLIGHT_TIMEOUT_ENABLE = yes needs RGB_MATRIX_ENABLE = yes or LED_MATRIX_ENABLE = yes)
endif
endif
OPT_DEFS += -DBACKLIGHT_TIMEOUT_ENABLE
ifeq ($(strip $(RGB_MATRIX_ENABLE)), yes)
OPT_DEFS += -DRGB_MATRIX_TIMEOUT=RGB_MATRIX_TIMEOUT_INFINITE
endif
ifeq ($(strip $(LED_MATRIX_ENABLE)), yes)
OPT_DEFS += -DLED_MATRIX_TIMEOUT=LED_MATRIX_TIMEOUT_INFINITE
endif
KC_SETTINGS_ENABLE = yes
endif

# Storage and VIA access for the optional lighting features.
ifeq ($(strip $(KC_SETTINGS_ENABLE)), yes)
OPT_DEFS += -DKC_SETTINGS_ENABLE
SRC += $(KEYCHRON_COMMON_DIR)/kc_settings.c
endif

# OpenRGB / VialRGB Direct mode over USB Raw HID.
ifeq ($(strip $(KEYCHRON_VIALRGB_ENABLE)), yes)
ifneq ($(strip $(RGB_MATRIX_ENABLE)), yes)
$(error KEYCHRON_VIALRGB_ENABLE = yes needs RGB_MATRIX_ENABLE = yes)
endif
OPT_DEFS += -DKEYCHRON_VIALRGB_ENABLE -DRGB_MATRIX_DIRECT_ENABLE
SRC += $(KEYCHRON_COMMON_DIR)/rgb/openrgb_vialrgb.c
endif

# Auto-generate VIA and Keychron Launcher JSON definitions matching the compiled firmware.
# Output files (via_<target>.json and via_<target>_launcher.json) are written next to the
# firmware binary in $(BUILD_DIR) and copied to the repository root (matched by .gitignore).
# Pass KEYCHRON_VIA_JSON_AUTO=no to skip.
KEYCHRON_VIA_JSON_AUTO ?= yes
ifeq ($(strip $(KEYCHRON_VIA_JSON_AUTO)), yes)
ifeq ($(strip $(RGB_MATRIX_ENABLE)), yes)
cpfirmware: keychron_via_json
.PHONY: keychron_via_json
keychron_via_json: cpfirmware_qmk
	@if [ "$(strip $(VIA_ENABLE))" = "yes" ] && [ -f "$(INTERMEDIATE_OUTPUT)/cflags.txt" ]; then \
		python3 "$(TOP_DIR)/util/keychron_gen_via_json.py" --allow-missing-stock --obj-dir "$(INTERMEDIATE_OUTPUT)" \
			"$(TOP_DIR)" "$(KEYBOARD)" "$(KEYMAP)" auto "$(BUILD_DIR)/via_$(TARGET).json" >/dev/null && \
		if [ -f "$(BUILD_DIR)/via_$(TARGET).json" ]; then \
			$(COPY) "$(BUILD_DIR)/via_$(TARGET).json" "via_$(TARGET).json" && \
			printf "Generated VIA JSON: via_$(TARGET).json\n" && \
			python3 "$(TOP_DIR)/util/keychron_gen_via_json.py" --launcher --allow-missing-stock --obj-dir "$(INTERMEDIATE_OUTPUT)" \
				"$(TOP_DIR)" "$(KEYBOARD)" "$(KEYMAP)" auto "$(BUILD_DIR)/via_$(TARGET)_launcher.json" >/dev/null && \
			$(COPY) "$(BUILD_DIR)/via_$(TARGET)_launcher.json" "via_$(TARGET)_launcher.json" && \
			printf "Generated Launcher JSON: via_$(TARGET)_launcher.json\n"; \
		fi; \
	fi
endif
endif
