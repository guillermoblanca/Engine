"""inc_hand_saw: a panel hand saw for the first-person hand: a closed wooden grip round the fist, a tapering bright blade, teeth toward -X.
The tool's frame of inctools.py (the first-person hand's contract, IncrementalApp AddHand): the handle along +Y from the origin, y = 0.22 in
the fist, the working edge toward -X, the flat faces toward +-Z (the camera sees the profile)."""
import pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I, inctools as T
importlib.reload(I); importlib.reload(T)
from mathutils import Matrix

NAME = "inc_hand_saw"


def build():
    I.start()
    M = Matrix.Identity(4)
    T.hand_saw(M)
    return I.finish(NAME, views=((0.25, -1.0, 0.25), (-0.9, -0.6, 0.4)))


if __name__ == "__main__":
    build()
