"""proxytests (ticket 5814): the offline tests of proxy/tests, proxy/tools/test_cfgini.py and proxy/tools/test_vp64helper.py,
each of which builds its own small programs from the proxy's and the helper's sources with the proxy's compiler and runs
them: no game, no server, no build output of the take. Nothing ran them before (research/06-tooling-and-workflows/test-health-on-main.md section 12.2).

Only a list: tools/release/stages/proxysuites.py runs it and says when it fails (its docstring). In the intermediate
tier's standard plan; carried while the compiler and the sources named in tools/release/tiers/store.py are equal.
The scripts of proxy/tests that start the take's server are in stages/servertests.py.

What only this machine has, looked for before the suite starts (a missing one fails by name): the local EXE address tables
(seven suites), the kept test saves (test_bgsave), one plug-in and one music file of the game (test_miles_guard).

Floors: the counts of the measured sweep, main of 2026-12-19 (validation-tiers.md section 34).
"""
from __future__ import annotations

from stages import proxysuites as P

DEPENDS = ['build']
ISSUE = '5814'
T = 'proxy/tests/'
SAVES = 'C:/c5-64bit-work/keep/vp55-saves/'      # test_bgsave.py's own default folder: project test saves, read only
SAVES_HOW = 'a kept project test save: the backup has it, D:/c5-64bit-backup/mirror/work/keep/vp55-saves'
TABLES = ('{exe_tables}', None),


def S(name, floor, minutes, folder=None, **kw):
    return P.HostSuite(name, floor, minutes, T + (f'{folder}/' if folder else '') + name + '.py', **kw)


SUITES = (
    S('test_addrspace', 17, 15, 'addrspace'),
    S('test_bgsave', 93, 20, 'bgsave', needs=((SAVES + 'REL55-TINY_0008.Civ5Save', SAVES_HOW),
                                             (SAVES + 'MPK55-STD-T0019.Civ5Save', SAVES_HOW))),
    S('test_brief_movement', 9, 10, 'brief_movement'),
    # prints no count: its "ok" lines are counted, so a machine without the VS 2008 environment ("skip injected") is
    # under the floor
    S('test_build_settings', 10, 10, summary=r'^test_build_settings: PASS\r?$', count=r'^ok   '),
    # the helper's routine that edits the player's config.ini; every path of it under its own folder since ticket 5815
    P.HostSuite('test_cfgini', 14, 10, 'proxy/tools/test_cfgini.py', ('--asan',)),
    S('test_combat_hold', 15, 10, 'combat_hold', needs=TABLES),
    S('test_combat_hold_stall', 14, 10, 'combat_hold_stall'),
    S('test_core_wake', 11, 10, 'core_wake'),
    S('test_crash_filter', 332, 20),
    S('test_desync_line', 12, 10, 'desync_line'),  # ticket 6047
    S('test_drawlists', 40, 15, 'drawlists', needs=TABLES),
    S('test_effect_player', 12, 10, 'effect_player'),
    S('test_exe_box', 10, 15, 'exe_box'),
    S('test_farm_guard_proxy', 11, 10, needs=TABLES),
    S('test_inert', 9, 10, 'reload_after_game'),
    S('test_inout', 20, 10, 'inout'),
    S('test_label_guard', 11, 10, 'label_guard', needs=TABLES),
    S('test_libref', 14, 10, 'libref'),
    S('test_livereload', 10, 10, 'livereload', needs=TABLES),
    S('test_log_queue', 41, 15, 'log_queue'),
    S('test_luacrossing', 14, 10, 'luacrossing'),
    S('test_luaexec', 9, 10, 'luaexec'),
    S('test_lualean', 11, 10, 'lualean'),  # ticket 5605
    S('test_luamultret', 9, 10, 'luamultret'),
    S('test_mapanswer', 13, 10, 'mapanswer'),
    S('test_miles_guard', 12, 10, 'miles_guard', args=('--game', '{render_game_dir}'),
      needs=(('{render_game_dir}/miles/win32/mssogg.asi', None), ('{render_game_dir}/Assets/Sounds/Streamed/Music', None))),
    S('test_minimap_fog', 15, 10, 'minimap_fog', needs=TABLES),
    S('test_music_state', 10, 10, 'music_state', needs=TABLES),
    S('test_name_trim', 13, 10, 'name_trim'),
    S('test_options_boot', 13, 10, 'options_boot'),
    S('test_periodic_looks', 18, 10, 'periodic_looks'),  # ticket 5954
    S('test_plotwrap', 26, 10, 'plotwrap'),  # tickets 5873, 5913
    S('test_report_commit', 144, 10, 'report_commit'),
    S('test_report_nonfatal', 18, 10, 'report_nonfatal', needs=TABLES),
    S('test_report_processor', 55, 10, 'report_processor'),
    S('test_route_s', 9, 10, 'route_s'),
    S('test_sound_exec', 12, 10, 'sound_exec'),
    S('test_thread_stop', 7, 10, 'thread_stop'),
    S('test_turnstatus', 9, 10, 'turnstatus'),
    S('test_ui_bridge', 9, 10, 'ui_bridge'),
    # the helper's whole suite (tickets 5816, 5830); --all: a check left out is exit 1. VP64_OPTIONS empty = not set: its cases
    # expect the options file beside the config.ini each of them names, and the suite guards the player's own files itself
    P.HostSuite('test_vp64helper', 1231, 40, 'proxy/tools/test_vp64helper.py', ('--asan', '--all'), short_names=True,
                env=(('VP64_OPTIONS', ''),)),
    P.HostSuite('test_proxy_setup_fp', 11, 10, 'proxy/tools/test_proxy_setup_fp.py', ('--asan',)),  # ticket 5436
    # ticket 5669: the in-game options menu's table and screen
    S('test_vp64_menu', 49, 15, 'vp64_menu', needs=TABLES),
    S('test_vp64_menu_ui', 51, 10, 'vp64_menu_ui'),
    S('test_wait_note', 12, 10, 'wait_note'),
    S('test_wall_release', 80, 15, 'wall_release', needs=TABLES),
    S('test_wheel', 9, 10, 'wheel'),
)


# Every test script of proxy/tests is in SUITES, in stages/servertests.py or here: pattern -> why it is not run here
# (test_tier_hostlists.py fails for a new script that is in none of them).
OUTSIDE = {
    'proxy/tests/test_purity_drops.py': 'areas.json suite static-proxy-server runs it in both tiers',
    'proxy/tests/wire_protocol/test_wire_pin.py': 'areas.json suite proxy-wire-pin runs it in both tiers',
    'proxy/tests/test_served_exception_text.py': 'starts the server with a stand-in game three times and needs the DLL '
                                                 'build folder, the third-party folder and a database: by hand',
}


def inputs(ctx):
    return P.inputs_of(SUITES)


def run(ctx):
    return P.run_list(ctx, SUITES, 'proxytests', ISSUE, keep_going=True)
