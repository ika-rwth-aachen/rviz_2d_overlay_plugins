# Copyright Institute for Automotive Engineering (ika), RWTH Aachen University
# SPDX-License-Identifier: BSD-3-Clause

"""Run the rendering test on an automatically selected virtual X display."""

import os
import select
import subprocess
import sys


def main():
    read_fd, write_fd = os.pipe()
    server = None
    try:
        server = subprocess.Popen(
            [sys.argv[1], '-displayfd', str(write_fd), '-screen', '0', '1280x900x24', '-nolisten', 'tcp'],
            pass_fds=(write_fd,), stdout=subprocess.DEVNULL)
        os.close(write_fd)
        write_fd = None
        if not select.select([read_fd], [], [], 10)[0]:
            raise RuntimeError('Xvfb did not start')
        display = os.read(read_fd, 64).decode().strip()
        if not display.isdecimal():
            raise RuntimeError('Xvfb failed to select a display')
        environment = dict(os.environ, DISPLAY=':' + display, LIBGL_ALWAYS_SOFTWARE='1')
        return subprocess.run(sys.argv[2:], env=environment, timeout=45).returncode
    finally:
        os.close(read_fd)
        if write_fd is not None:
            os.close(write_fd)
        if server is not None:
            server.terminate()
            try:
                server.wait(timeout=5)
            except subprocess.TimeoutExpired:
                server.kill()
                server.wait()


if __name__ == '__main__':
    sys.exit(main())
