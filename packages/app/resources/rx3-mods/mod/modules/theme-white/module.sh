#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Light theme. The code lives in the performance core's shared object; this
# module only announces the mode.

module_begin theme-white theme_white

theme_white_prepare()
{
    # Which mode the deck starts in is the DJ's, kept on the drive. The older
    # one-word RX3_RUNTIME/display file still counts when settings.cfg is silent.
    mode=$(module_setting theme-white.mode "")
    if [ -z "$mode" ] && [ -r "$USB/RX3_RUNTIME/display" ]; then
        IFS= read -r mode < "$USB/RX3_RUNTIME/display" || :
    fi
    # The deck always starts dark, as the player does; SHIFT + SHORTCUT and
    # Utility turn it light and back. A drive that wants it light from the
    # start says so.
    case "$mode" in
        dark)   letter=d; described="dark, and it stays dark" ;;
        light)  letter=l; described="light from the first frame, switchable" ;;
        wait)   letter=w; described="light, once the player has painted once" ;;
        ''|switch) letter=s; described="dark, switchable" ;;
        *)
            letter=s
            described="dark, switchable"
            say "Display mode: '$mode' is not a mode; starting dark and switchable"
            ;;
    esac

    module_export RX3_THEME "$letter" "Light theme"
    say "Display mode prepared: $described"
}

theme_white_after_launch()
{
    say "DISPLAY MODE: Utility or SHIFT + SHORTCUT switches between DARK and LIGHT"
    say "Light images, text inks, waveform pane and Utility row: hardware validation pending"
}

register_prepare_hook theme_white_prepare
register_after_launch_hook theme_white_after_launch
