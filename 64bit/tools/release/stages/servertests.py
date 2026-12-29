"""servertests (ticket 5814): the host tests of server/tests, and the three scripts of proxy/tests that start the take's
server. Most build small programs of their own with the server's compiler; the rest run the take's build: the server
started so that it ends before a game (a library missing, another wire protocol, a stand-in for the EXE), the DLL's import
table, the render library. No game, no save loaded by the DLL, no window (a hidden desktop). Nothing ran them before
(research/06-tooling-and-workflows/test-health-on-main.md section 12.3, which also says what is left out and why).

Only a list: tools/release/stages/proxysuites.py runs it and says when it fails (its docstring). In the intermediate
tier's standard plan; carried while the x64 DLL, its source, the compiler and the sources named in
tools/release/tiers/store.py are equal. About half of the runners print no count of their own: the checks their programs
report, or their PASS lines, are counted then (`count`).

Floors: the counts of the measured sweep, main of 2026-12-19 (validation-tiers.md section 34).
"""
from __future__ import annotations

from stages import proxysuites as P

DEPENDS = ['build']
ISSUE = '5814'
T = 'server/tests/'
ASAN = ('--asan',)
SRC = ('--src', '{x64_src}')
BIN = ('--bin', '{x64_out}/bin')
BUILD = ('--build', '{x64_out}')
STUBS = ('--stubs', '{x64_out}/deps/stubs')
RENDER = ('--render-build', '{x64_out}/render')
PROGRAMS = r'(\d+) (?:checks )?passed, 0 failed'     # what the C++ programs of server/tests print


def S(name, floor, minutes, folder=None, args=ASAN, root=T, scratch='--out', **kw):
    return P.HostSuite(name, floor, minutes, root + (f'{folder}/' if folder else '') + name + '.py', args,
                       scratch=scratch, **kw)


def OK(name, *a, count=PROGRAMS, **kw):
    """A runner that ends with "<name>: OK (0 failing)" (or OK and nothing else)."""
    return S(name, *a, summary=rf'^{name}: OK\b', count=count, **kw)


def PASS(name, *a, **kw):
    """A runner that ends with one "<name>: <part>: PASS" line for each part."""
    return S(name, *a, summary=rf'^{name}: .*: PASS\r?$', count=PROGRAMS, **kw)


SUITES = (
    # the server's files, log and reports
    OK('run_vfs_test', 17, 10, args=()),
    S('run_fileexist_test', 46, 10, 'fileexist'),
    S('run_gamefolder_test', 108, 10, 'gamefolder'),
    S('run_runfolder_test', 66, 10, 'runfolder'),
    S('run_wbpath_test', 72, 10, 'wbpath'),
    S('run_readahead_test', 9, 10, 'readahead'),
    OK('run_rt_ring_test', 10, 10, args=()),
    OK('run_power_test', 3, 10, args=('--server-exe', '{x64_out}/bin/VP64Server.exe'), count=r'^PASS\b'),
    S('run_preinit_report_test', 5, 10, args=BIN, count=r', (\d+) passed, 0 failed',
      summary=r'^run_preinit_report_test: \d+ cases, \d+ passed, 0 failed'),
    S('run_stdout_console_test', 4, 10, args=BIN, count=r', (\d+) passed, 0 failed',
      summary=r'^run_stdout_console_test: \d+ arms, \d+ passed, 0 failed'),
    S('run_crashdump_test', 28, 10, 'crashdump'),
    # options, turn budget, limits
    OK('run_budget_test', 836, 10, 'budget'),
    PASS('run_hidden_embark_test', 72, 10, 'hidden_embark'),
    PASS('run_dll_keys_test', 16, 10, 'dll_keys'),   # ticket 5645
    PASS('run_defer_ai_diplomacy_test', 76, 10, 'defer_ai_diplomacy'),
    PASS('run_liveterrain_seed_test', 7, 10, 'liveterrain_seed', args=SRC),
    PASS('run_live_apply_test', 98, 10, 'live_apply'),
    PASS('run_live_options_test', 148, 10, 'live_options'),
    S('run_player_limits_test', 45, 10, 'limits', args=ASAN + BIN + SRC,
      summary=r'^run_player_limits_test: PASS \((\d+) checks, 0 failed\)',
      count=r'^run_player_limits_test: PASS \((\d+) checks, 0 failed\)'),
    # multiplayer
    PASS('run_mp_digest_test', 242, 10, 'mp'),
    PASS('run_mp_peers_test', 114, 10, 'mp/peers'),   # ticket 6046
    PASS('run_sync_recv_server_test', 90, 10, 'mp/sync_recv'),
    PASS('run_sync_send_server_test', 40, 10, 'mp/sync_send'),
    S('test_sync_recv', 189, 15, 'sync', args=BUILD + SRC + ('--lua-dir', '{game_dir}'), root='proxy/tests/',
      scratch='--scratch'),
    S('test_sync_send', 120, 15, 'sync', args=BUILD + SRC + ('--lua-dir', '{game_dir}'), root='proxy/tests/',
      scratch='--scratch'),
    S('test_sync_archive', 50, 15, 'sync_archive', args=BUILD + ('--lua-dir', '{game_dir}'), root='proxy/tests/',
      scratch='--scratch'),
    S('test_join_guard', 27, 10, 'join_guard', args=BUILD + ('--lua-dir', '{game_dir}'), root='proxy/tests/',
      scratch='--scratch'),
    # Lua and the DLL's objects across the boundary
    OK('run_luaraise_test', 60693, 10, 'luaraise', args=()),
    S('test_lua_result', 26, 10, 'remote/lua_result', args=ASAN + STUBS + SRC),
    S('test_lua_sweep', 22, 10, 'remote/lua_sweep', args=ASAN + STUBS + SRC),
    S('test_stale_instance', 51, 10, 'remote/stale_instance', args=ASAN + STUBS + SRC),
    S('test_libref_server', 13, 10, 'remote/libref', args=(), scratch='--scratch'),
    S('test_luacrossing_server', 15, 10, 'remote/luacrossing', args=(), scratch='--scratch'),
    S('test_lualean_server', 9, 10, 'remote/lualean', args=(), scratch='--scratch'),   # ticket 5605
    PASS('run_active_team_test', 126, 10, 'remote', args=SRC),
    # reports, handshakes, the recorded database writes
    S('test_dll_fatal_report', 107, 15, 'remote', args=ASAN + ('--build-out', '{x64_out}')),
    S('test_exe_crash_report', 265, 20, 'remote', args=ASAN + ('--build-out', '{x64_out}')),
    S('test_savemods', 79, 15, 'remote'),
    S('test_savehead', 90, 15, 'remote/savehead', args=()),   # ticket 5997
    S('test_failclosed', 28, 15, 'failclosed', args=BIN),   # ticket 6016
    S('test_stack_overflow', 11, 10, 'crashlog', args=ASAN + BUILD),   # ticket 6041
    S('test_crtend', 58, 15, 'crtend', args=BIN),   # ticket 6034
    S('test_report_vpdata', 209, 10, 'report_vpdata', needs=(('{exe_tables}', None),)),   # ticket 5938; its proxy side
    S('test_dll_interface_version', 46, 20, 'remote', args=ASAN + ('--dll-src', '{x64_src}')),
    S('test_wire_protocol', 15, 10, 'remote', args=BUILD),
    # unittest: a skipped case ends with "OK (skipped=1)", which is not the summary line
    S('test_db_import_coverage', 3, 5, 'remote', args=(), scratch='',
      env=(('C5_DB_COVERAGE_DLLS', '{x64_out}/bin/' + P.DLL),), summary=r'^OK\r?$', count=r'^Ran (\d+) tests? in '),
    # the render feed
    OK('run_feed_test', 1596, 10, 'feed'),
    OK('run_remote_feed_test', 844, 10, 'feed', args=ASAN + SRC),
    OK('run_render_events_test', 92, 10, 'feed', args=ASAN + ('--dll-src', '{x64_src}')),
    OK('run_ui_record_test', 68, 10, 'feed'),
    S('test_run_db_write_test', 5, 5, 'db', args=(), scratch='', env=(('C5_DB_TEST_BIN', '{x64_out}/bin'),),
      summary=r'^OK\r?$', count=r'^Ran (\d+) tests? in '),
    S('test_consumers', 20, 10, 'feed', args=(), summary=r'^test_consumers: \d+ passed, 0 failed',
      count=r'^test_consumers: (\d+) passed'),
    # fights, effects, extras, unit records
    OK('run_trigger_emitter_test', 9874, 10, 'effects'),
    OK('run_effect_routes_test', 471, 10, 'effects', args=RENDER),
    OK('run_particle_divert_test', 91, 10, 'effects', args=RENDER),
    OK('run_walk_effects_test', 95, 10, 'effects', args=RENDER),
    S('test_particles_key', 17, 5, 'effects', args=(), scratch='', summary=r'^test_particles_key: PASS\b', count=r'^ok   '),
    OK('run_extras_test', 2386, 15, 'extras'),
    OK('run_units_records_test', 264, 10, 'units'),
    OK('run_units_seed_test', 452, 10, 'units'),
    OK('run_units_fights_test', 46868, 10, 'units'),
    OK('run_units_queue_test', 17086, 10, 'units'),
    OK('run_units_seam_test', 216, 10, 'units'),
)


# Every test script of server/tests is in SUITES or here: pattern -> why it is not run here (test_tier_hostlists.py fails
# for a new script that is in neither).
BY_HAND = 'plays fights or extras on the game\'s art: needs the scene programs, the scene library and an install'
OUTSIDE = {
    'server/tests/test_render_args_upstream.py': 'areas.json suite static-proxy-server runs it in both tiers',
    'server/tests/feed/test_render_events_define.py': 'areas.json suite static-proxy-server runs it in both tiers',
    'server/tests/render/*': 'server/tests/render/run_all.py: every render test program on an installed game, alone on the '
                             'machine (RULE A), at render merges',
    'server/tests/effects/run_*_scenes.py': BY_HAND,
    'server/tests/extras/*_scenes.py': BY_HAND,
    'server/tests/effects/test_product_switches.py': 'its second half needs a scene program built for one branch and skips '
                                                     'without it',
    'server/tests/units/test_units_runner.py': BY_HAND,
    'server/tests/units/run_units_missing_art_test.py': BY_HAND,
    'server/tests/units/live/test_art_records.py': 'areas.json suite tools-small runs it in the intermediate tier',
    'server/tests/db/run_db_write_test.py': 'judges a batch of database writes by a limit of 0.5 s on the disk: red or green '
                                            'by what runs beside it',
    'server/tests/db/run_second_activation_test.py': 'plays a headless game: a place of its own',
    'server/tests/load/run_load_water_test.py': 'plays a headless game: a place of its own',
    'server/tests/guard/test_server_child_guard.py': 'needs the harness\'s native programs (tools/harness/native/build.bat)',
    'server/tests/tools/test_*.py': 'their live halves play a headless game and skip without it',
}


def inputs(ctx):
    return P.inputs_of(SUITES)


def run(ctx):
    return P.run_list(ctx, SUITES, 'servertests', ISSUE, keep_going=True)
