# Prefer the kilix-modules checkouts when that workspace is present.
# A clone with no module tree keeps the vendored third_party copies.
# KIT_VENDOR is that vendored root. KILIX_MODULES overrides the workspace.

KILIX_MODULES ?= $(HOME)/gpu_terminal/kilix-modules
KIT_VENDOR ?= third_party

ifeq ($(origin KITTY_TERMINAL_SESSION_DIR), undefined)
ifneq ($(wildcard $(KILIX_MODULES)/kitty-terminal-session/include/kitty_terminal_session.h),)
KITTY_TERMINAL_SESSION_DIR := $(KILIX_MODULES)/kitty-terminal-session
else
KITTY_TERMINAL_SESSION_DIR := $(KIT_VENDOR)/kitty-terminal-session
endif
endif

ifeq ($(origin KITTY_FRAMEBUFFER_DIR), undefined)
ifneq ($(wildcard $(KILIX_MODULES)/kitty-framebuffer/include/kitty_framebuffer.h),)
KITTY_FRAMEBUFFER_DIR := $(KILIX_MODULES)/kitty-framebuffer
else
KITTY_FRAMEBUFFER_DIR := $(KITTY_TERMINAL_SESSION_DIR)/third_party/kitty-framebuffer
endif
endif

ifeq ($(origin KITTY_INPUT_DIR), undefined)
ifneq ($(wildcard $(KILIX_MODULES)/kitty-input/include/kitty_input.h),)
KITTY_INPUT_DIR := $(KILIX_MODULES)/kitty-input
else
KITTY_INPUT_DIR := $(KITTY_TERMINAL_SESSION_DIR)/third_party/kitty-input
endif
endif

ifeq ($(origin KITTY_KEYBOARD_DIR), undefined)
KITTY_KEYBOARD_DIR := $(KITTY_INPUT_DIR)/third_party/kitty_keyboard
endif

ifeq ($(origin SOFT_RASTER_DIR), undefined)
ifneq ($(wildcard $(KILIX_MODULES)/soft-raster/include/soft_raster.h),)
SOFT_RASTER_DIR := $(KILIX_MODULES)/soft-raster
else
SOFT_RASTER_DIR := $(KIT_VENDOR)/soft-raster
endif
endif

ifeq ($(origin PCM_MIXER_DIR), undefined)
ifneq ($(wildcard $(KILIX_MODULES)/pcm-mixer/include/pcm_mixer.h),)
PCM_MIXER_DIR := $(KILIX_MODULES)/pcm-mixer
else
PCM_MIXER_DIR := $(KIT_VENDOR)/pcm-mixer
endif
endif

ifeq ($(origin KILIX_STATE_DIR), undefined)
ifneq ($(wildcard $(KILIX_MODULES)/kilix-state/include/kilix_state.h),)
KILIX_STATE_DIR := $(KILIX_MODULES)/kilix-state
else
KILIX_STATE_DIR := $(KIT_VENDOR)/kilix-state
endif
endif
