"""Exercise admin persistence without starting a server or touching its files."""
from pathlib import Path
import sys
import tempfile
from unittest.mock import patch

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "server" / "runtime"))
import host


def check(directory):
    path = directory / "admins.yaml"
    assert host.admins() == "*" and path.is_file()
    assert host.update_admin("Scout", False) == "ok"
    assert host.admins() == "* Scout"
    original = path.read_bytes()
    assert host.update_admin("SCOUT", False) == "ok" and path.read_bytes() == original
    assert host.update_admin("scout", True) == "ok" and host.admins() == "*"
    path.write_bytes(b"non_admins: # restrictions\r\n  - 'Bee' # B\r\n")
    assert host.update_admin("Mac", False) == "ok"
    assert host.admins() == "* Bee Mac"
    assert host.update_admin("bee", True) == host.update_admin("MAC", True) == "ok"
    assert host.admins() == "*"
    assert path.read_bytes() == b"non_admins: [] # restrictions\r\n  # B\r\n"
    for empty in (b"", b"# header", b"admins: []\n", b"admins: # staff\n"):
        path.write_bytes(empty)
        assert host.update_admin("New_1", True) == "ok"
        assert host.admins() == "New_1"
        assert host.update_admin("New_1", False) == "ok"
        assert host.admins() == ""
        assert path.read_bytes().startswith(empty.split(b"admins:")[0])

    path.write_bytes(b'\xef\xbb\xbf# staff\r\nadmins: [Scout, "scout", \'Scout\', A-B] # keep\r\n')
    original = path.read_bytes()
    assert host.update_admin("Scout", True) == host.update_admin("Other", False) == "ok"
    assert path.read_bytes() == original
    assert host.update_admin("Scout", False) == "ok"
    assert path.read_bytes() == b'\xef\xbb\xbf# staff\r\nadmins: ["scout", A-B] # keep\r\n'
    assert host.update_admin("Scout", True) == "ok"
    assert host.admins() == "scout A-B Scout"

    path.write_bytes(b"admins: # team\r\n  - 'Bee' # B\r\n  - Mac\r\n  - Bee\r\n# end\r\n")
    assert host.update_admin("Bee", False) == "ok"
    assert host.update_admin("Player_16", True) == "ok"
    assert host.admins() == "Mac Player_16"
    assert path.read_bytes() == b'admins: # team\r\n  # B\r\n  - Mac\r\n  - "Player_16"\r\n# end\r\n'
    original = path.read_bytes()
    for invalid in ("", "a" * 17, "a b", "a\n", "é", "x'"):
        assert host.update_admin(invalid, True) == "failed"
        assert path.read_bytes() == original

    with patch.object(Path, "replace", side_effect=OSError("locked")):
        assert host.update_admin("Mac", False) == "failed"
    assert path.read_bytes() == original and list(directory.iterdir()) == [path]
    changed = b"admins: [Other]\n"
    with patch.object(Path, "read_bytes", side_effect=[original, changed]):
        assert host.update_admin("Mac", False) == "changed"
    assert path.read_bytes() == original and list(directory.iterdir()) == [path]

    for broken in (b"non_admins: [Mac", b"non_admins: []\nadmins: []", b"non_admins: [*]",
                   b"admins: [Mac", b"admins: [Mac,,Bob]", b"admins: [Mac, 'bad name']",
                   b"admins: [Mac]\nadmins: []", b"admins:\n  - Mac\n  other: []", b"\xff"):
        path.write_bytes(broken)
        assert host.admins() == ""
        assert host.update_admin("Mac", False) == host.update_admin("Bob", True) == "failed"
        assert path.read_bytes() == broken


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as folder, patch.object(host, "root", Path(folder) / "engine"):
        check(Path(folder))
    print("PASS: admin list edits, exact names, comments, malformed input and failed saves")
