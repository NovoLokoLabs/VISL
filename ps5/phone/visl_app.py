#!/usr/bin/env python3
"""The phone screen of VISL, with a picture or (VISL_PLAIN=1) without: a picture that starts hidden would stay blank. Every app a mod adds is a copy of it with its own root name (payload/tel.hpp writes it in);
name, words, rows and picture come while it runs. Built with FruitBasket's phonekit (hadobedo, GPL-3.0)."""
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.join(HERE, 'layout'))
from phonekit import App
from phonekit.ui import *
app = App(name='VISL', slug='vislapp0', glyph='APP_ICON_CONTACTS_SMALL', version='1.0', description='Apps of mods', game='01.002.001')
ICONS = ['APP_ICON_CONTACTS_SMALL', 'APP_ICON_TEXT_MESSENGER_SMALL', 'APP_ICON_SOCIAL_MEDIA_SMALL', 'APP_ICON_PHONE_SMALL']
PLAIN = os.environ.get('VISL_PLAIN') == '1'
pic = None if PLAIN else app.picture(os.path.join(HERE, 'blank.png'), 256)
@app.screen
def screen():
    return stack('STACK_Visl', [
        label('TXT_VislName', ' ', 'WIDGET_HEADER_TEXT', LP(ha='HALIGN_CENTER', m=(0, 8, 0, 0)), size=46, binding=bind_text(TEXT(0))),
        label('TXT_VislWords', ' ', 'WIDGET_SUBHEADER_TEXT', LP(ha='HALIGN_CENTER'), size=30, color='COLOR_TEXT_LIGHT_EMPHASIS_LOW', binding=bind_text(TEXT(1))),
    ] + ([] if PLAIN else [image('IMG_VislPic', pic, LP(640, 640, ha='HALIGN_CENTER'))]) + [
        list_view('LIST_Visl', rows=24, icons=ICONS),
    ])
if __name__ == '__main__': app.main()
