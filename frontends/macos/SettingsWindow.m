/*
 * A2600SettingsWindow -- see SettingsWindow.h.
 *
 * Same keys and defaults as the other frontends' Preferences, so a machine
 * configured in one comes up the same in another. The controller types, the
 * analog switches, the port a gamepad plays and the volume apply at once; the
 * TV format, and audio, gamepads and FujiNet on or off, restart the session
 * when the window closes.
 *
 * Copyright (C) 2026 Thomas Cherryhomes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#import "SettingsWindow.h"

#import "help/HelpWindow.h"

FUJI_SETTINGS_STORE(store, a2600session);
FUJI_SETTINGS_PADS(pads, a2600session);

@implementation A2600SettingsWindow {
    a2600session *_session;
    NSPopUpButton *_types[2];
    NSGridRow *_typeNotes[2];
}

+ (NSArray<NSString *> *)paneNames
{
    return @[ @"Machine", @"Audio", @"Input", @"FujiNet" ];
}

- (instancetype)initWithSession:(a2600session *)session
{
    self = [super initWithSession:session store:&store pads:&pads];
    if (!self) return nil;
    _session = session;
    self.holdsBadAddress = YES;
    return self;
}

- (NSButton *)helpButton { return A2600HelpButton(nil); }
- (void)setHelpContext:(NSString *)context { A2600SetHelpContext(self.window, context); }
- (void)resetBindings { a2600session_bindings_reset(_session); }

- (void)set:(NSString *)key value:(int)value
{
    if ([key hasPrefix:@"analog_"]) {
        a2600session_set_int(_session, key.UTF8String, value);
        a2600session_set_analog(_session, [self get:@"analog_joystick" fallback:1],
                                [self get:@"analog_paddle" fallback:1],
                                [self get:@"analog_driving" fallback:1]);
    } else if ([key isEqual:@"volume"]) {
        a2600session_set_volume(_session, value);
    } else {
        [super set:key value:value];
    }
}

/* ---- Machine ------------------------------------------------------------- */

- (NSView *)buildMachinePane
{
    FujiSettingsForm *form = [self form];
    [form addLabel:@"TV format" control:[self popUp:FujiSettingsNames(a2600_tv_format_name)
                                                key:@"tv_format" fallback:A2600_TV_AUTO]];
    [form addNote:@"Restarts the session when this window closes."];
    return form;
}

/* ---- Input --------------------------------------------------------------- */

- (void)typeChanged:(NSPopUpButton *)sender
{
    a2600session_set_port_type(_session, (int)sender.tag, (int)sender.indexOfSelectedItem);
    [self refreshPorts];
    if (self.onInput) self.onInput();
}

/* What Stella attached on each port. */
- (void)refreshPorts
{
    const BOOL taken = a2600session_keyportari_attached(_session) != 0;
    for (int port = 0; port < 2; port++) {
        const int type = a2600session_port_type(_session, port);
        if (type >= 0 && type < _types[port].numberOfItems && _types[port].indexOfSelectedItem != type)
            [_types[port] selectItemAtIndex:type];
        /* the KeyPortari takes both ports while it is attached */
        _types[port].enabled = !taken;
        const char *found = a2600_ctrl_type_name(a2600session_detected_port_type(_session, port));
        [FujiSettingsForm setNote:_typeNotes[port] text:
            taken ? @"The KeyPortari has it (Machine menu)."
            : type != A2600_CTRL_AUTO ? @"Forced for every cartridge."
            : [NSString stringWithFormat:@"Auto: Stella attached %s.", found ? found : "nothing"]];
    }
}

/* Which gamepad sticks may drive which controller. */
- (NSView *)analogBoxes
{
    NSArray<NSString *> *keys = @[ @"analog_joystick", @"analog_paddle", @"analog_driving" ];
    NSArray<NSString *> *titles = @[ @"Joystick", @"Paddles", @"Driving" ];
    NSMutableArray<NSView *> *boxes = [NSMutableArray array];
    for (NSUInteger i = 0; i < keys.count; i++)
        [boxes addObject:[self box:titles[i] key:keys[i] fallback:1]];
    return [NSStackView stackViewWithViews:boxes];
}

- (NSView *)buildInputPane
{
    FujiSettingsForm *form = [self form];
    for (int port = 0; port < 2; port++) {
        _types[port] = FujiSettingsPopUp(FujiSettingsNames(a2600_ctrl_type_name),
                                         a2600session_port_type(_session, port),
                                         self, @selector(typeChanged:));
        _types[port].tag = port;
        [form addLabel:port ? @"Right port" : @"Left port" control:_types[port]];
        _typeNotes[port] = [form addNote:@""];
    }
    [form beginGroup];
    [self addPads:@[ @"Automatic", @"Left port", @"Right port" ] label:@"Plays on" into:form];
    [form addLabel:@"Analog sticks drive" control:[self analogBoxes]];
    [form addNote:@"These apply at once."];
    [form beginGroup];
    [form addLabel:nil control:[self box:@"Enable gamepads" key:@"enable_gamepad" fallback:1]];
    [form addNote:@"Restarts the session when this window closes."];
    [form beginGroup];
    [self addControlsInto:form];
    return form;
}

- (NSView *)buildPane:(NSString *)name
{
    if ([name isEqual:@"Machine"]) return [self buildMachinePane];
    if ([name isEqual:@"Audio"]) return [self audioPaneWithVolume:YES];
    if ([name isEqual:@"Input"]) return [self buildInputPane];
    return [self fujiNetPane:@"127.0.0.1:11504"];
}

- (void)panesBuilt
{
    [super panesBuilt];
    [self refreshPorts];
    [self fitWindow];
}

- (void)tick
{
    [super tick];
    [self refreshPorts];
}
@end
