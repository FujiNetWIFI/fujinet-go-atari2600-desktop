/*
 * A2600SettingsWindow -- the Settings window: Machine, Audio, Input and
 * FujiNet. See SettingsWindow.m, and settings/ for what every machine shares.
 *
 * Copyright (C) 2026 Thomas Cherryhomes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#import "settings/SettingsPanes.h"

#include "a2600session.h"

@interface A2600SettingsWindow : FujiSettingsPanes
- (instancetype)initWithSession:(a2600session *)session;
@end
