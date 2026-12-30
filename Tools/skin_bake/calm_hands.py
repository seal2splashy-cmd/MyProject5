"""calm_hands.py - runs last, after two_arms.py. The creases on the back of his hands join up into rings from a yard away: half of that goes, the pores stay.
   python calm_hands.py <folder with T_Body_BC_AH.png> <folder to write to>
Same rule as the others: what comes out is made from the MetaHuman's skin and stays out of the repo."""
import sys, shutil
import numpy as np, cv2
SRC, OUT = sys.argv[1] + '/', sys.argv[2] + '/'
z = np.load('/home/claude/bake/masks.npz'); IY, IX = z['IY'], z['IX']; P = np.load('/home/claude/bake/raster_4096.npz')['pos'][IY, IX].astype(np.float32)
B = cv2.imread(SRC + 'T_Body_BC_AH.png', -1); R = B.shape[0]
c = B[..., :3].astype(np.float32) / 255.; lin = np.where(c <= .04045, c / 12.92, ((c + .055) / 1.055) ** 2.4)
m = np.zeros((R, R), np.float32); m[IY, IX] = 1; hand = np.zeros((R, R), np.float32); hand[IY, IX] = np.clip((np.abs(P[:, 0]) - 38.) / 4., 0, 1)
def soft(im, s): return cv2.GaussianBlur(im * m[..., None], (0, 0), s) / np.maximum(cv2.GaussianBlur(m, (0, 0), s), 1e-3)[..., None]
near, mid = np.maximum(soft(lin, 1.7), 1e-4), np.maximum(soft(lin, 30.), 1e-4)
new = mid * (near / mid) ** .42 * np.clip(lin / near, .3, 2.5)
k = (hand * m)[..., None]; lin = lin * (1 - k) + new * k
B[..., :3] = np.clip(np.where(lin <= .0031308, lin * 12.92, 1.055 * np.maximum(lin, 1e-6) ** (1 / 2.4) - .055) * 255. + .5, 0, 255)
cv2.imwrite(OUT + 'T_Body_BC_AH.png', B)
