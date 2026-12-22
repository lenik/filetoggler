#!/usr/bin/env python3
"""Full end-to-end test suite for filetoggler (CLI + bash completion + real X11 GUI)."""

import os
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path


def run(cmd, *, cwd=None, env=None, check=True, timeout=15):
    return subprocess.run(
        cmd,
        cwd=cwd,
        env=env,
        stdin=subprocess.DEVNULL,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        check=check,
        timeout=timeout,
    )


def test_build_artifacts(build_dir: Path):
    print("[1/4] Checking build artifacts and symlinks...")
    ft_cli = build_dir / "filetoggler"
    ft_gui = build_dir / "filetoggler-gui"
    ft_link = build_dir / "ft"
    ft_gui_link = build_dir / "ft-gui"

    assert ft_cli.is_file() and os.access(ft_cli, os.X_OK), f"missing {ft_cli}"
    assert ft_gui.is_file() and os.access(ft_gui, os.X_OK), f"missing {ft_gui}"
    assert ft_link.is_symlink(), f"{ft_link} must be a symlink"
    assert os.readlink(ft_link) == "filetoggler", f"unexpected target for {ft_link}"
    assert ft_gui_link.is_symlink(), f"{ft_gui_link} must be a symlink"
    assert os.readlink(ft_gui_link) == "filetoggler-gui", f"unexpected target for {ft_gui_link}"

    # Verify CLI binary has no wxWidgets dependency, GUI binary does
    if shutil.which("ldd"):
        cli_ldd = run(["ldd", str(ft_cli)]).stdout
        gui_ldd = run(["ldd", str(ft_gui)]).stdout
        assert "libwx_" not in cli_ldd, "CLI binary should not link against wxWidgets"
        assert "libwx_" in gui_ldd, "GUI binary should link against wxWidgets"
    print("  OK")


def test_cli_e2e(build_dir: Path):
    print("[2/4] Running CLI E2E tests (ft, filetoggler, ft-gui CLI mode)...")
    ft = str(build_dir / "ft")
    ft_gui = str(build_dir / "ft-gui")

    # --help & --version on both binaries
    h_cli = run([ft, "--help"]).stdout
    assert "Usage: filetoggler" in h_cli
    h_gui = run([ft_gui, "--help"]).stdout
    assert "Usage: filetoggler-gui" in h_gui

    v_cli = run([ft, "--version"]).stdout
    assert v_cli.startswith("filetoggler ")
    v_gui = run([ft_gui, "--version"]).stdout
    assert v_gui.startswith("filetoggler-gui ")

    # CLI with no args fails with rc 2
    r_noargs = run([ft], check=False)
    assert r_noargs.returncode == 2

    # ft-gui -o /nonexistent fails cleanly without hanging
    r_badopen = run([ft_gui, "-o", "/nonexistent_dir_for_ft_test_12345"], check=False)
    assert r_badopen.returncode == 2

    with tempfile.TemporaryDirectory(prefix="ft_e2e_cli_") as td:
        d = Path(td)
        (d / "a.txt").write_text("alpha")
        (d / "b.txt").write_text("beta")
        (d / "-dash.txt").write_text("dash")
        (d / "中文.txt").write_text("utf8")
        (d / "sub").mkdir()
        (d / "sub" / "f.txt").write_text("nested")

        # Disable with -C DIR and multiple files (regression: must not skip first file)
        run([ft, "-C", str(d), "-d", "a.txt", "b.txt"])
        assert not (d / "a.txt").exists() and (d / ".disable.d" / "a.txt").exists()
        assert not (d / "b.txt").exists() and (d / ".disable.d" / "b.txt").exists()

        # Dry run must not change anything
        r_dry = run([ft, "-C", str(d), "-n", "-v", "-e", "a.txt"])
        assert "move:" in r_dry.stderr
        assert not (d / "a.txt").exists()

        # Toggle disabled path directly restores it (no nested .disable.d/.disable.d)
        run([ft, ".disable.d/a.txt"], cwd=d)
        assert (d / "a.txt").exists()
        assert not (d / ".disable.d" / "a.txt").exists()
        assert not (d / ".disable.d" / ".disable.d").exists()

        # Enable b.txt via ft-gui in CLI mode WITH NO DISPLAY!
        env_no_display = dict(os.environ)
        env_no_display.pop("DISPLAY", None)
        run([ft_gui, "-e", "b.txt"], cwd=d, env=env_no_display)
        assert (d / "b.txt").exists()

        # Custom disabled dir, prefix, suffix
        run([ft, "-D", ".off", "-p", "__", "-s", ".bak", "-d", "中文.txt"], cwd=d)
        assert not (d / "中文.txt").exists()
        assert (d / ".off" / "__中文.txt.bak").exists()
        run([ft, "-D", ".off", "-p", "__", "-s", ".bak", "-e", "中文.txt"], cwd=d)
        assert (d / "中文.txt").exists()

        # Double-dash filename starting with '-'
        run([ft, "--", "-dash.txt"], cwd=d)
        assert not (d / "-dash.txt").exists()
        assert (d / ".disable.d" / "-dash.txt").exists()
        run([ft, "--", "-dash.txt"], cwd=d)
        assert (d / "-dash.txt").exists()

        # Toggle directory
        run([ft, "sub"], cwd=d)
        assert not (d / "sub").exists()
        assert (d / ".disable.d" / "sub" / "f.txt").exists()
        run([ft, "sub"], cwd=d)
        assert (d / "sub" / "f.txt").exists()

        # Quiet mode suppresses errors on missing file
        r_quiet = run([ft, "-q", "nope.txt"], cwd=d, check=False)
        assert r_quiet.returncode == 2
        assert r_quiet.stderr == ""

    print("  OK")


def test_completion_e2e(build_dir: Path):
    print("[3/4] Running bash completion E2E tests...")
    ft = str(build_dir / "ft")

    with tempfile.TemporaryDirectory(prefix="ft_e2e_comp_") as td:
        d = Path(td)
        (d / "apple.txt").write_text("1")
        (d / "apricot.txt").write_text("2")
        (d / ".disable.d").mkdir()
        (d / ".disable.d" / "avocado.txt").write_text("3")
        (d / ".disable.d" / "profile").mkdir()
        (d / ".disable.d" / "profile" / "Profile 1").write_text("avocado.txt\n")
        (d / "dir1").mkdir()

        # Option completion
        opts = run([ft, "--complete-bash", "1", "ft", "--dis"], cwd=d).stdout.splitlines()
        assert "--disable" in opts
        assert "--disabled-dir" in opts

        # File completion includes enabled & disabled, excludes profile metadata dir
        files = run([ft, "--complete-bash", "1", "ft", "a"], cwd=d).stdout.splitlines()
        assert set(files) == {"apple.txt", "apricot.txt", "avocado.txt"}

        all_files = run([ft, "--complete-bash", "1", "ft", ""], cwd=d).stdout.splitlines()
        assert "profile" not in all_files

        # Directory completion after -C
        dirs = run([ft, "--complete-bash", "2", "ft", "-C", "d"], cwd=d).stdout.splitlines()
        assert "dir1" in dirs

    print("  OK")


def wait_for_window(pid: int, env: dict, timeout: float = 10.0) -> str:
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        r = run(
            ["xdotool", "search", "--pid", str(pid), "--onlyvisible"],
            env=env,
            check=False,
        )
        wins = [w.strip() for w in r.stdout.splitlines() if w.strip()]
        if wins:
            return wins[0]
        time.sleep(0.1)
    raise RuntimeError(f"Timed out waiting for visible window for pid {pid}")


def assert_alive(proc: subprocess.Popen, step: str):
    rc = proc.poll()
    if rc is not None:
        out, err = proc.communicate(timeout=2)
        raise AssertionError(
            f"ft-gui exited unexpectedly during '{step}' with rc={rc}\n"
            f"STDOUT:\n{out}\nSTDERR:\n{err}"
        )


def test_real_gui_e2e(build_dir: Path):
    print("[4/4] Running real X11 GUI E2E test (ft-gui under Xvfb + xdotool)...")
    if not shutil.which("xvfb-run") or not shutil.which("xdotool"):
        print("  SKIPPED (xvfb-run or xdotool not found)")
        return

    if os.environ.get("FT_E2E_IN_XVFB") != "1":
        env = dict(os.environ)
        env["FT_E2E_IN_XVFB"] = "1"
        r = subprocess.run(
            ["xvfb-run", "-a", "-s", "-screen 0 1280x800x24", sys.executable, __file__, str(build_dir), "--gui-only"],
            env=env,
            stdin=subprocess.DEVNULL,
            text=True,
            timeout=60,
        )
        assert r.returncode == 0, f"GUI E2E child failed with rc={r.returncode}"
        print("  OK")
        return

    ft_gui = str(build_dir / "ft-gui")
    gui_env = dict(os.environ)
    gui_env["GTK_A11Y"] = "none"

    with tempfile.TemporaryDirectory(prefix="ft_e2e_gui_") as td:
        d = Path(td)
        (d / "alpha.txt").write_text("alpha content")
        (d / "beta.txt").write_text("beta content")
        (d / "zebra.txt").write_text("zebra content")
        (d / ".hidden.txt").write_text("hidden")
        (d / "temp.txt~").write_text("backup")
        (d / "subdir").mkdir()
        (d / "subdir" / "inside.txt").write_text("inside")

        proc = subprocess.Popen(
            [ft_gui, "-o", str(d)],
            stdin=subprocess.DEVNULL,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
            env=gui_env,
        )

        try:
            win = wait_for_window(proc.pid, gui_env)
            time.sleep(0.4)
            assert_alive(proc, "startup")

            run(["xdotool", "windowfocus", "--sync", win], env=gui_env)
            # Click inside the right-hand file list area so it has focus
            run(["xdotool", "mousemove", "--window", win, "500", "250", "click", "1"], env=gui_env)
            time.sleep(0.2)

            # 1. Rapid Ctrl+1 / Ctrl+2 / Ctrl+3 view switching (the reported crash!)
            for key in ["ctrl+1", "ctrl+3", "ctrl+2", "ctrl+1", "ctrl+3", "ctrl+1", "ctrl+2"]:
                run(["xdotool", "key", key], env=gui_env)
                time.sleep(0.2)
                assert_alive(proc, f"view switch {key}")

            # 2. Zoom controls across all 3 view modes
            for mode_key in ["ctrl+2", "ctrl+1", "ctrl+3"]:
                run(["xdotool", "key", mode_key], env=gui_env)
                time.sleep(0.15)
                for zkey in ["ctrl+equal", "ctrl+plus", "ctrl+minus", "ctrl+0", "F5"]:
                    run(["xdotool", "key", zkey], env=gui_env)
                    time.sleep(0.1)
                    assert_alive(proc, f"{mode_key} + {zkey}")

            # 3. Hidden / backup toggles
            for key in ["ctrl+h", "ctrl+k", "ctrl+h", "ctrl+k"]:
                run(["xdotool", "key", key], env=gui_env)
                time.sleep(0.15)
                assert_alive(proc, f"filter {key}")

            # 4. Return to List view, type-to-find 'z' -> zebra.txt, press Delete -> disables on disk!
            run(["xdotool", "key", "ctrl+2"], env=gui_env)
            time.sleep(0.2)
            run(["xdotool", "mousemove", "--window", win, "500", "250", "click", "1"], env=gui_env)
            time.sleep(0.15)
            run(["xdotool", "key", "z"], env=gui_env)
            time.sleep(0.2)
            run(["xdotool", "key", "Delete"], env=gui_env)
            time.sleep(0.3)
            assert_alive(proc, "disable zebra.txt via Delete")
            assert not (d / "zebra.txt").exists(), "zebra.txt should have been disabled"
            assert (d / ".disable.d" / "zebra.txt").exists(), ".disable.d/zebra.txt should exist"

            # Type-to-find 'z' again immediately (buffer cleared on action) and press Return -> re-enables!
            run(["xdotool", "key", "z"], env=gui_env)
            time.sleep(0.2)
            run(["xdotool", "key", "Return"], env=gui_env)
            time.sleep(0.3)
            assert_alive(proc, "enable zebra.txt via Return")
            assert (d / "zebra.txt").exists(), "zebra.txt should have been re-enabled"

            # 5. Test Space toggle in Icon view (Ctrl+1) and Compact view (Ctrl+3)
            run(["xdotool", "key", "ctrl+1"], env=gui_env)
            time.sleep(0.25)
            run(["xdotool", "key", "b"], env=gui_env)
            time.sleep(0.2)
            run(["xdotool", "key", "space"], env=gui_env)
            time.sleep(0.3)
            assert_alive(proc, "toggle beta.txt in Icon view")
            assert not (d / "beta.txt").exists() and (d / ".disable.d" / "beta.txt").exists(), (
                f"Expected beta.txt disabled; dir={[p.name for p in d.iterdir()]}, "
                f"disabled={[p.name for p in (d / '.disable.d').iterdir()] if (d / '.disable.d').exists() else []}"
            )

            run(["xdotool", "key", "ctrl+3"], env=gui_env)
            time.sleep(0.25)
            run(["xdotool", "key", "b"], env=gui_env)
            time.sleep(0.2)
            run(["xdotool", "key", "space"], env=gui_env)
            time.sleep(0.3)
            assert_alive(proc, "toggle beta.txt in Compact view")
            assert (d / "beta.txt").exists()

            # 6. Test F2 inline rename WITH A SPACE in the new name!
            # (Verifies Space & Return are NOT hijacked by menu accelerators!)
            run(["xdotool", "key", "ctrl+2"], env=gui_env)
            time.sleep(0.25)
            run(["xdotool", "key", "a"], env=gui_env)
            time.sleep(0.2)
            run(["xdotool", "key", "F2"], env=gui_env)
            time.sleep(0.3)
            run(["xdotool", "type", "--delay", "25", "my alpha.txt"], env=gui_env)
            time.sleep(0.15)
            run(["xdotool", "key", "Return"], env=gui_env)
            time.sleep(0.4)
            assert_alive(proc, "F2 inline rename")
            assert (d / "my alpha.txt").exists(), (
                f"Expected 'my alpha.txt' after F2 rename; dir has: {[p.name for p in d.iterdir()]}"
            )
            assert not (d / "alpha.txt").exists()

            # 7. Test type-to-find timer auto-clears buffer after 700ms (no action in between)
            run(["xdotool", "key", "z"], env=gui_env)
            time.sleep(0.9)
            run(["xdotool", "key", "b"], env=gui_env)
            time.sleep(0.2)
            run(["xdotool", "key", "Delete"], env=gui_env)
            time.sleep(0.3)
            assert_alive(proc, "type-to-find timer reset")
            assert not (d / "beta.txt").exists() and (d / ".disable.d" / "beta.txt").exists()

            # 8. Clean exit via Ctrl+Q
            run(["xdotool", "key", "ctrl+q"], env=gui_env)
            out, err = proc.communicate(timeout=5)
            assert proc.returncode == 0, f"Expected exit 0 after Ctrl+Q, got {proc.returncode}\nSTDOUT:\n{out}\nSTDERR:\n{err}"
            assert "assert " not in err.lower(), f"wxWidgets assertion found in stderr:\n{err}"
            assert "assert " not in out.lower(), f"wxWidgets assertion found in stdout:\n{out}"
        finally:
            if proc.poll() is None:
                proc.terminate()
                try:
                    proc.wait(timeout=3)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    proc.wait()


def main():
    if len(sys.argv) < 2 or len(sys.argv) > 3:
        print(f"Usage: {sys.argv[0]} <build_dir> [--gui-only]", file=sys.stderr)
        return 2
    build_dir = Path(sys.argv[1]).resolve()
    if len(sys.argv) == 3 and sys.argv[2] == "--gui-only":
        test_real_gui_e2e(build_dir)
        return 0
    test_build_artifacts(build_dir)
    test_cli_e2e(build_dir)
    test_completion_e2e(build_dir)
    test_real_gui_e2e(build_dir)
    print("ALL E2E TESTS PASSED!")
    return 0


if __name__ == "__main__":
    sys.exit(main())
