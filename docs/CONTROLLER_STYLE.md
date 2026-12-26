# Controller style

The game shows buttons in three ways:

## 1. Pictures (nearly everything)

The texts contain markers such as `<BUTTON_00>`, and the game puts a small picture there; on the
GameCube disc there are eleven of them. The same file also holds the pictures of the Xbox version, 
which this game never used. The setting "Controller style" copies the Xbox ones over the GameCube 
ones in the running game's memory, from the player's own disc files.

No picture from the game may be included in the release.

| Button on an Xbox | GameCube | Size | Shown with "Xbox" |
|---|---|---|---|
| A | `button_ngc_a` | 32x32 | from the disc (`button_xbx_a`) |
| B | `button_ngc_b` | 32x32 | from the disc (`button_xbx_b`) |
| X | `button_ngc_x` | 32x32 | from the disc (`button_xbx_x`) |
| Y | `button_ngc_y` | 32x32 | from the disc (`button_xbx_y`) |
| D-pad | `cntr_NGC_Dpad` | 32x32 | from the disc (`cntr_XBX_Dpad`) |
| Left stick | `cntr_NGC_Lanl` | 32x32 | from the disc (`cntr_XBX_Lanl`) |
| Right stick | `cntr_NGC_Ranl` | 32x32 | from the disc (`cntr_XBX_Ranl`) |
| Menu (Start) | `cntr_NGC_strt` | 64x64 | from the disc (`cntr_XBX_strt`, 32x32, doubled) |
| LT (L) | `button_ngc_l` | 32x32 | our own picture, `button_xbx_LT.png` |
| RT (R) | `button_ngc_r` | 32x32 | our own picture, `button_xbx_RT.png` |
| RB (Z) | `button_ngc_z` | 32x32 | our own picture, `button_xbx_RB.png` |

## 2. Pictures that are not in the texts

Neither names a GameCube button:

- The green pause symbol in the pause menu
- The silver D-pad (`d_pad_callout`, 32x32)

## 3. Plain words (extra instructions)

Drawn with the game's font from the text file `quickdat.arc`, in every language:

- "Please press START to begin."
- "Please reconnect the controller and press START to continue." and similar
- "Please press A to continue." in a few memory card messages

They fit an Xbox controller well enough, so they stay as they are.
