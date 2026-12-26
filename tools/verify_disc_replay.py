#!/usr/bin/env python3
"""Check the native disc replay viewer's trajectory and natural return against PCSX2 Software."""
import argparse
import hashlib
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import tempfile


# Disc filename, first and last consecutive PCSX2 samples to hash, final input on return.
# SCES-50294 and PBPX-95503 v1.10, foreground Demo in PCSX2 2.8.2 Software.
CASES = {
    'pal_s8': ('L0S0008_p', 1, 4992, 4992, 'bb7cd61ae1502c6e6a37ece744263c8ff165b73cc8a4e7938f10088f88cc0733'),
    'pal_tt1': ('AT010001_p', 4, 2337, 2337, '0fde81f7fac5676616678af59ed27d890e4870a7bf02dad961ab679398eed51a'),
    'us_a1': ('L0A0001', 50, 500, 2896, '4d412882cb31bef17989dbdd3d2b2b294c74e7fd9211e09271a5fd5f62560818'),
    'bundled_tt1': ('AT010001', 147, 1476, 1476, '9b5118aff9486d22b53086451c9877783612e0ae799fa0bdde7777ac852ba368'),
    'bundled_b4': ('L0B0004', 230, 550, 2811, '7caf90c28c4b1dd0b50f25a704824e93e867039006ebec2a17ec3be691b2c0c7'),
    'menu_ia4': ('LIA0004', 1, 2820, 2820, '705a83a9112d542808de998c1642a31a4ad974c80f6c70e43a56aba507451e7e'),
}


def commands(first, last, menu_event=None):
    # GDB drives this comparison. The trace mode below needs neither it nor Pillow.
    from verify_x64_replay import CLOSE, GDB_SETUP
    setup = GDB_SETUP
    if menu_event:
        setup += f"""
tbreak *memorycard_warning
run
set $status=getGameStatus()
set {{char[8]}}$status->menu.event="{menu_event}"
set $pc=(void*)main_license_test
tbreak qm_demo
continue
tbreak RacePS2Base::virtual_41
continue
"""
    return setup + f"""
python
import hashlib
digest = hashlib.sha256()
previous = 0
class Sample(gdb.Breakpoint):
    def stop(self):
        global previous
        car = gdb.parse_and_eval('dc->org->entries->cars[0]->state')
        frame = int(car['input']['rec']['rec']['frames'])
        if frame != previous + 1:
            raise gdb.GdbError(f'Input skipped or repeated at {{frame}}')
        previous = frame
        if frame == 1:
            gdb.execute('set variable s_replayStep=6')
        if {first} <= frame <= {last}:
            st = car['st']
            read = gdb.selected_inferior().read_memory
            digest.update(read(st['pos'].address, 12))
            digest.update(read(st['yaw'].address, 4))
        return False
probe = Sample('pc_replay_sync_frame', internal=True)
end
{'finish' if menu_event else 'run'}
python print('DISC-REPLAY', previous, digest.hexdigest())
""" + ('python probe.enabled=False\n' + CLOSE if menu_event else '')


def traced(binary, disc, work, ini, name, first, last, seconds):
    """Play the replay without a debugger: the game writes the first car's states itself.

    macOS lets a debugger control a process only with Developer Mode on. The
    game's GT3PC_REPLAY_TRACE file holds the values the GDB probe reads at
    pc_replay_sync_frame: the input's number, position and yaw of every frame.
    """
    shared = work / 'shared'
    shared.mkdir(parents=True)
    (shared / 'gt3pc.ini').write_text(ini)
    trace = work / 'trace.bin'
    env = dict(os.environ, XDG_DATA_HOME=str(work / 'data'), XDG_CONFIG_HOME=str(work / 'config'),
               XDG_CACHE_HOME=str(work / 'cache'), GT3PC_REPLAY_TRACE=str(trace))
    # R2 steps the replay's speed up to its limit of 8X. Presses before the replay starts do nothing.
    keys = ','.join(f'{t}:R' for t in range(6, 30, 2))
    process = subprocess.run([binary, '--data', disc, '--shared', shared, '--new-game', '--run-for', str(seconds),
                              '--test-replay', 'demo/' + name, '--test-keys', keys],
                             cwd=work, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                             text=True, errors='replace', timeout=seconds + 30)
    log = process.stdout
    if process.returncode:
        raise RuntimeError(f'{binary}: the game failed\n{log[-2400:]}')
    records = trace.read_bytes() if trace.exists() else b''
    digest = hashlib.sha256()
    previous = 0
    for at in range(0, len(records) - 19, 20):
        frame, = struct.unpack_from('<i', records, at)
        if frame != previous + 1:
            raise RuntimeError(f'Input skipped or repeated at {frame}')
        previous = frame
        if first <= frame <= last:
            digest.update(records[at + 4:at + 20])
    return log + f'\nDISC-REPLAY {previous} {digest.hexdigest()}\n'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('disc', type=Path)
    parser.add_argument('--binary', required=True, type=Path)
    parser.add_argument('--case', required=True, choices=CASES)
    parser.add_argument('--trace', action='store_true',
                        help="read the game's own replay trace instead of probing it with GDB")
    args = parser.parse_args()
    name, first, last, end, digest = CASES[args.case]
    menu = args.case.startswith('menu_')
    if menu and args.trace:
        parser.error('the menu cases need GDB to choose their event')
    with tempfile.TemporaryDirectory(prefix='gt3-disc-replay-') as temp:
        work = Path(temp)
        disc = args.disc.resolve()
        marker = disc / 'gt3pc_install.txt'
        mounted = any(line.startswith('image ') for line in marker.read_text().splitlines())
        if mounted:
            # Read directly from the image even when the installed plain name is a PC recording.
            disc = work / 'disc'
            disc.mkdir()
            shutil.copyfile(marker, disc / marker.name)
        if args.case.startswith('bundled_') or menu:
            if not mounted:
                # Override only the demo in a private copy of the directory layout.
                source = disc
                disc = work / 'disc'
                disc.mkdir()
                for entry in source.iterdir():
                    if entry.name != 'demo':
                        (disc / entry.name).symlink_to(entry)
            (disc / 'demo').mkdir()
            shutil.copyfile(Path(__file__).resolve().parents[1] / 'demo' / name, disc / 'demo' / name)
        ini = '[Display]\nWidth=640\nHeight=480\nRefresh=60\n[Graphics]\nVSync=0\n'
        if args.trace:
            log = traced(args.binary.resolve(), disc, work, ini, name, first, last, 80)
        else:
            from verify_x64_replay import run_game
            keys = ['--test-keys', '5:Right,6:Right,7:Z'] if menu else ['--test-replay', 'demo/' + name]
            log = run_game(args.binary.resolve(), disc, work, ini,
                           commands(first, last, name if menu else None), keys, 80, validation=False)
    if not re.search(rf'^DISC-REPLAY {end} {digest}$', log, re.M) or (not menu and 'game: main returned 0' not in log):
        raise RuntimeError(f'{name} diverged or failed to return at input {end}\n{log[-1700:]}')
    print(f'{name} matched inputs {first} through {last} and returned at input {end}')


if __name__ == '__main__':
    main()
