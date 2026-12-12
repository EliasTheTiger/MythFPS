"""Rewrite OBJ files between axis conventions if the UE importer needs it.
Usage: python obj_axis.py <mode> file1.obj [file2.obj ...]
  zup_to_yup : (x, y, z) -> (x, z, -y)   for importers that expect Y-up files
  mirror_y   : (x, y, z) -> (x, -y, z)   and flips winding (if left/right come out swapped)
  flip       : reverse the winding of every face (if meshes come out inside-out)"""
import sys

def convert(path, mode):
    out = []
    for line in open(path):
        t = line.split()
        if t and t[0] in ("v", "vn") and mode in ("zup_to_yup", "mirror_y"):
            x, y, z = map(float, t[1:4])
            x, y, z = (x, z, -y) if mode == "zup_to_yup" else (x, -y, z)
            out.append(f"{t[0]} {x:.4f} {y:.4f} {z:.4f}\n")
        elif t and t[0] == "f" and mode in ("mirror_y", "flip"):
            out.append("f " + " ".join([t[1]] + t[2:][::-1]) + "\n")
        else:
            out.append(line)
    open(path, "w").writelines(out)

if __name__ == "__main__":
    mode = sys.argv[1]
    for p in sys.argv[2:]:
        convert(p, mode); print("converted", p)
