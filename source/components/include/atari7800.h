// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      atari7800.h
//      Purpose :   Single include file for the whole library
//      Date :      28th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include "common_module.h"                                                          // Hardware & logging
#include "cpu6502.h"                                                                // The 6502
#include "display_module.h"                                                         // HDMI display
#include "usb_module.h"                                                             // USB devices
#include "keyboard_module.h"                                                        // Keyboard
#include "hid_module.h"                                                             // Mouse and gamepad
#include "sound_module.h"                                                           // Sound output
#include "storage_module.h"                                                         // Files : the SD card
