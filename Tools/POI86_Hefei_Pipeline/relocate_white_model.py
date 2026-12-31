"""
把 HefeiBuildingWhiteModel 的 Cesium3DTileset 加载路径
从 file:///E:/GBA/hefei_tiles/tileset.json
改到项目内的 file:///D:/UrealEngie/gameBaseFatapro/Content/CesiumData/hefei_tiles/tileset.json

UE 的 uasset 里 FString 序列化格式: int32 长度(含 null 终止符) + 单字节字符串 + null。
路径变长必须同步改长度前缀，否则后续属性反序列化会错位。
"""
import struct
import shutil
import sys

ASSET = r"D:\UrealEngie\gameBaseFatapro\Content\__ExternalActors__\GameMap\GameMap\2\5P\S5LCEAD2IP8TU855UWNTWH.uasset"
BAK = ASSET + ".bak_before_relocate"
OLD = b"file:///E:/GBA/hefei_tiles/tileset.json"
NEW = b"file:///D:/UrealEngie/gameBaseFatapro/Content/CesiumData/hefei_tiles/tileset.json"


def main():
    data = open(ASSET, "rb").read()
    i = data.find(OLD)
    if i < 0:
        print("OLD URL not found; maybe already relocated")
        if data.find(NEW) >= 0:
            print("NEW URL already present -> nothing to do")
            return 0
        print("ERROR: neither old nor new URL found", file=sys.stderr)
        return 1

    prefix_off = i - 4
    old_len = struct.unpack("<i", data[prefix_off:prefix_off + 4])[0]
    if old_len != len(OLD) + 1:
        print("ERROR: unexpected FString length prefix %d (expected %d)" % (old_len, len(OLD) + 1), file=sys.stderr)
        return 1

    shutil.copy2(ASSET, BAK)
    print("backup:", BAK)

    new_len = len(NEW) + 1
    patched = data[:prefix_off] + struct.pack("<i", new_len) + NEW + b"\x00" + data[i + len(OLD) + 1:]
    open(ASSET, "wb").write(patched)

    # verify
    chk = open(ASSET, "rb").read()
    j = chk.find(NEW)
    assert j > 0, "new URL missing after write"
    assert struct.unpack("<i", chk[j - 4:j])[0] == new_len, "length prefix mismatch"
    print("OK: %d -> %d bytes" % (len(data), len(patched)))
    print("new URL offset:", j, "length prefix:", new_len)
    return 0


if __name__ == "__main__":
    sys.exit(main())
