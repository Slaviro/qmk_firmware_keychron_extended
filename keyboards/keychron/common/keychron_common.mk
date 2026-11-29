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

# The Ripple effect is built by rgb/rgb.mk, which is only used with Keychron's RGB module.
ifeq ($(strip $(RIPPLE_ENABLE)), yes)
ifneq ($(strip $(RGB_MATRIX_ENABLE))$(strip $(KEYCHRON_RGB_ENABLE)), yesyes)
$(error RIPPLE_ENABLE = yes needs an RGB Matrix board with KEYCHRON_RGB_ENABLE = yes)
endif
endif

# One backlight idle timeout for cable, Bluetooth and 2.4 GHz, see kc_settings.h.
ifeq ($(strip $(BACKLIGHT_TIMEOUT_ENABLE)), yes)
OPT_DEFS += -DBACKLIGHT_TIMEOUT_ENABLE
KC_SETTINGS_ENABLE = yes
endif

ifeq ($(strip $(HEATMAP_PLUS_ENABLE)), yes)
ifneq ($(strip $(RGB_MATRIX_ENABLE))$(strip $(KEYCHRON_RGB_ENABLE)), yesyes)
$(error HEATMAP_PLUS_ENABLE = yes needs an RGB Matrix board with KEYCHRON_RGB_ENABLE = yes)
endif
endif

# Storage and VIA access for the optional lighting features.
ifeq ($(strip $(KC_SETTINGS_ENABLE)), yes)
OPT_DEFS += -DKC_SETTINGS_ENABLE
SRC += $(KEYCHRON_COMMON_DIR)/kc_settings.c
endif
