#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Minimal private-bus portal for press, repeat, release and session cleanup tests."""
import dbus
import dbus.service
from dbus.mainloop.glib import DBusGMainLoop
from gi.repository import GLib

DESKTOP = "/org/freedesktop/portal/desktop"
REQUEST = "org.freedesktop.portal.Request"
SHORTCUTS = "org.freedesktop.portal.GlobalShortcuts"
SESSION = "org.freedesktop.portal.Session"
ACTION = "dewtype-push-to-talk"


class Request(dbus.service.Object):
    @dbus.service.signal(REQUEST, "ua{sv}")
    def Response(self, code, result):
        pass


class Session(dbus.service.Object):
    @dbus.service.method(SESSION, in_signature="", out_signature="")
    def Close(self):
        pass


class Portal(dbus.service.Object):
    def __init__(self, bus):
        self.bus = bus
        self.objects = []
        self.session = ""
        super().__init__(bus, DESKTOP)

    def request(self, sender, opts):
        path = f"{DESKTOP}/request/{sender[1:].replace('.', '_')}/{opts['handle_token']}"
        obj = Request(self.bus, path)
        self.objects.append(obj)
        return obj, path

    @dbus.service.method(SHORTCUTS, in_signature="a{sv}", out_signature="o", sender_keyword="sender")
    def CreateSession(self, options, sender=None):
        obj, path = self.request(sender, options)
        self.session = f"{DESKTOP}/session/{sender[1:].replace('.', '_')}/{options['session_handle_token']}"
        self.objects.append(Session(self.bus, self.session))
        GLib.timeout_add(30, lambda: (obj.Response(0, {"session_handle": self.session}), False)[1])
        return path

    @dbus.service.method(SHORTCUTS, in_signature="oa(sa{sv})sa{sv}", out_signature="o", sender_keyword="sender")
    def BindShortcuts(self, session, shortcuts, parent, options, sender=None):
        obj, path = self.request(sender, options)
        assert session == self.session and len(shortcuts) == 1 and shortcuts[0][0] == ACTION
        result = dbus.Array([(ACTION, {"trigger_description": "Ctrl+Shift+F9"})], signature="(sa{sv})")
        GLib.timeout_add(35, lambda: (obj.Response(0, {"shortcuts": result}), False)[1])
        def fire(at, method, action):
            GLib.timeout_add(at, lambda: (method(session, action, at, {}), False)[1])
        fire(95, self.Activated, "unrelated")
        fire(140, self.Activated, ACTION)
        fire(180, self.Activated, ACTION)
        fire(390, self.Deactivated, "unrelated")
        fire(430, self.Deactivated, ACTION)
        return path

    @dbus.service.signal(SHORTCUTS, "osta{sv}")
    def Activated(self, session, action, stamp, options):
        pass

    @dbus.service.signal(SHORTCUTS, "osta{sv}")
    def Deactivated(self, session, action, stamp, options):
        pass


DBusGMainLoop(set_as_default=True)
bus = dbus.SessionBus()
name = dbus.service.BusName("org.freedesktop.portal.Desktop", bus=bus, do_not_queue=True)
portal = Portal(bus)
print("Mock shortcuts portal ready", flush=True)
GLib.MainLoop().run()
