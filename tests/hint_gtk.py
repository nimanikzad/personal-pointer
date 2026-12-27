#!/usr/bin/env python3
"""A small GTK window for the private KDE integration test."""

import gi

gi.require_version("Gtk", "4.0")
from gi.repository import Gtk


def activate(app):
    window = Gtk.ApplicationWindow(application=app, title="Pointer GTK Fixture")
    window.set_default_size(610, 360)
    content = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=12)
    for setter in (content.set_margin_top, content.set_margin_bottom,
                   content.set_margin_start, content.set_margin_end):
        setter(22)
    content.append(Gtk.Button(label="GTK test button"))
    content.append(Gtk.CheckButton(label="GTK test checkbox"))
    content.append(Gtk.Entry(placeholder_text="GTK input"))
    content.append(Gtk.LinkButton(uri="about:blank", label="GTK test link"))
    window.set_child(content)
    window.present()


app = Gtk.Application(application_id="local.nima.PersonalPointer.GtkFixture")
app.connect("activate", activate)
app.run([])
