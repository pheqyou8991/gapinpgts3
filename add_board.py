# Daftarin board xiao-gapin-pgt ke source xiaozhi (jalanin dari folder xiaozhi-esp32)
import pathlib, re, shutil, sys

here = pathlib.Path(__file__).resolve().parent
dst = pathlib.Path("main/boards/xiao-gapin-pgt")
dst.mkdir(parents=True, exist_ok=True)
for f in ("config.h", "config.json", "xiao_gapin_pgt_board.cc"):
    shutil.copy(here / f, dst / f)

k = pathlib.Path("main/Kconfig.projbuild")
s = k.read_text(encoding="utf-8")
m = re.search(r"choice BOARD_TYPE\b.*?\n(?=[ \t]*config BOARD_TYPE_)", s, re.S)
if not m:
    sys.exit("choice BOARD_TYPE ga ketemu")
entry = ('    config BOARD_TYPE_XIAO_GAPIN_PGT\n'
         '        bool "XIAO GAPIN PGT"\n'
         '        depends on IDF_TARGET_ESP32S3\n')
k.write_text(s[:m.end()] + entry + s[m.end():], encoding="utf-8")

c = pathlib.Path("main/CMakeLists.txt")
lines = c.read_text(encoding="utf-8").splitlines(keepends=True)
branch = re.compile(r"^\s*(if|elseif|else|endif)\s*\(")
start = next((i for i, l in enumerate(lines)
              if re.match(r"^\s*(else)?if\s*\(\s*CONFIG_BOARD_TYPE_BREAD_COMPACT_WIFI_LCD\s*\)", l)), None)
if start is None:
    sys.exit("blok bread-compact-wifi-lcd ga ketemu")
end = next(i for i in range(start + 1, len(lines)) if branch.match(lines[i]))
block = lines[start + 1:end]
block = [re.sub(r'set\((BOARD_DIR|BOARD_TYPE)\s+[^)]*\)', r'set(\1 "xiao-gapin-pgt")', l) for l in block]
lines[end:end] = ["elseif(CONFIG_BOARD_TYPE_XIAO_GAPIN_PGT)\n"] + block
c.write_text("".join(lines), encoding="utf-8")
print("board terdaftar")
s, n = re.subn(r"\bPRIV_REQUIRES\b", "PRIV_REQUIRES esp_http_client mbedtls", c.read_text(encoding="utf-8"))
c.write_text(s, encoding="utf-8") if n else sys.exit("PRIV_REQUIRES ga ketemu")
