/*
 * settings_test: every pane of the Settings window is laid out cleanly; what applies
 * at once does; changes that wait for the window restart once when it closes;
 * and the controls still work when it is opened again.
 *
 * Copyright (C) 2026 Thomas Cherryhomes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#import "SettingsWindow.h"
#import "settings/SettingsChecks.h"

#include <string.h>

static void test(BOOL window, NSString *config, NSString *data, NSString *folder)
{
    a2600session_paths paths;
    memset(&paths, 0, sizeof paths);
    paths.config_dir = config.fileSystemRepresentation;
    paths.data_dir = data.fileSystemRepresentation;
    paths.fujinet_lib = "";
    a2600session *session = a2600session_new(&paths);
    check(session != NULL, @"a session");
    if (!session) return;

    __block int restarts = 0, displays = 0, opened = 0;
    A2600SettingsWindow *settings = [[A2600SettingsWindow alloc] initWithSession:session];
    settings.onRestart = ^{ restarts++; };
    settings.onDisplay = ^{ displays++; };
    settings.onControls = ^(BOOL open) { opened += open; };

    __block int inputs = 0;
    settings.onInput = ^{ inputs++; };
    checkPanes(settings, window, folder, @"2600");
    if (window) {
        [settings showPane:@"Input"];
        check(choose(settings.pane, @(a2600_ctrl_type_name(A2600_CTRL_AUTO + 1))) && inputs == 1 &&
              a2600session_port_type(session, 0) == A2600_CTRL_AUTO + 1, @"a controller can be chosen");
        check(shows(settings.pane, @"Forced for every cartridge."), @"the port says it is forced");
        check(toggle(settings.pane, @"Paddles") && a2600session_get_int(session, "analog_paddle", 1) == 0,
              @"an analog switch applies at once");
        [settings.window close];
        check(restarts == 0, @"what applies at once restarts nothing");

        [settings showPane:@"FujiNet"];
        check(toggle(settings.pane, @"Use external FujiNet") && restarts == 0,
              @"nothing restarts while the window is open");
        [settings.window close];
        check(restarts == 1, @"closing restarts once");
        [settings showPane:@"Input"];
        check(toggle(settings.pane, @"Open Controllers") && opened == 1,
              @"the Input pane works after the window was closed");
        [settings.window close];
        check(restarts == 1, @"closing with nothing to apply restarts nothing");
    }
    a2600session_free(session);
}

int main(int argc, const char *argv[])
{
    return settingsTestMain(argc, argv, test);
}
