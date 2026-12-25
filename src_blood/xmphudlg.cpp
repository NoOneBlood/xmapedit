
#include "common_game.h"
#include "db.h"
#include "preview.h"
#include "aadjust.h"
#include "xmphudlg.h"
#include "xmptools.h"
#include "xmpexplo.h"
#include "xmpmaped.h"
#include "xmpseqed.h"
#include "tile.h"
#include "hglt.h"
#include "sectorfx.h"

#define kMaxMessages        32
#define kMaxMessageLength   64

static char last2DMapState = 0;
static char gNoTransluc = 0;
static char gForceRedraw = 1;
SNAPSHOT_MANAGER mapState(boardSnapshotMake, boardSnapshotLoad);

// dialog helper function prototypes
static char helperSetPanAngle(DIALOG_ITEM* dialog, DIALOG_ITEM *control, BYTE key);
static char helperGetNextUnusedID(DIALOG_ITEM *pRoot, DIALOG_ITEM *control, BYTE key);
static char helperDoSectorFXDialog(DIALOG_ITEM *pRoot, DIALOG_ITEM *control, BYTE key);
static char helperAuditSound(DIALOG_ITEM *pRoot, DIALOG_ITEM *control, BYTE key);
static char helperPickItemTile(DIALOG_ITEM *pRoot, DIALOG_ITEM *control, BYTE key);
static char helperPickEnemyTile(DIALOG_ITEM*, DIALOG_ITEM *control, BYTE key);
static char helperPickIniMessage(DIALOG_ITEM*, DIALOG_ITEM *control, BYTE key);
static char helperSetFlags(DIALOG_ITEM*, DIALOG_ITEM *control, BYTE key);
static char helperXSectorSetData(DIALOG_ITEM* dialog, DIALOG_ITEM *control, BYTE key);
static char helperFindNextSide(DIALOG_ITEM* dialog, DIALOG_ITEM *control, BYTE key);
static char helperPickCustomDude(DIALOG_ITEM* dialog, DIALOG_ITEM *control, BYTE key);
static char helperPreviewFX(DIALOG_ITEM* dialog, DIALOG_ITEM *control, BYTE key);

static void sectFXPreviewInit(void);

static int dlgCountItems(DIALOG_ITEM* pDlg)
{
    int c = 1;
    while(pDlg->type != CONTROL_END) { pDlg++, c++; };
    return c;
}

int helperPickGibType(int nGib, int objType)
{
    SELITEM *e; VOIDLIST list(sizeof(SELITEM));
    short pic, pal, xr, yr; char title[32];
    int i;
    
    e = (SELITEM*)list.Add();
    strcpy(e->name, "None");
    e->picnum = -1;

    for (i = (objType == OBJ_WALL); i < LENGTH(gibList); i++)
    {
        GIBLIST* pEntry = &gibList[i];
        
        pic = pal = xr = yr = -1;
        
        if (pEntry->at0)
        {
            GIBFX* pGib = pEntry->at0;
            FXDATA* pFX = &gFXData[pGib->at0];
            pic = pFX->at12;
            
            if (pFX->at2 > 0)
               getSeqPrefs(pFX->at2, &pic, &xr, &yr, &pal);
        }
        else if (pEntry->at8)
        {
            if (objType == OBJ_WALL)
                continue;
            
            GIBTHING* pGib = pEntry->at8;
            pic = pGib->at4;
        }
        else
            continue;
        
        e = (SELITEM*)list.Add();
        
        sprintf(e->name, "%0.31s", pEntry->name);
        
        e->picnum = pic;
        e->group  = pEntry->group;
        e->pal    = pal;
        e->shade  = 0;
        e->id     = i + (objType == OBJ_SPRITE);
    }
    
    sprintf(title, "%s gib type", gSearchStatNames[objType]);
    if ((e = selectItem((SELITEM*)list.First(), list.Length(), nGib, title)) != NULL)
        return e->id;
    
    return -1;
}

struct DIALOG_INFO
{
    unsigned int objectType                 : 8;
    DIALOG_ITEM* dialog;
    void (*objectToDialog)(DIALOG_HANDLER*, int, char);
    void (*dialogToObject)(DIALOG_HANDLER*, int, char);
    const char* pHintGroup;
    signed int objectTypeHintID             : 8;
};

DIALOG_ITEM* FindItem(DIALOG_ITEM* dialog, int nID);
DIALOG_INFO* GetDialogInfo(DIALOG_ITEM* pDlg, int nID);

DIALOG_ITEM dlgXSprite[] =
{
    { NO,   1,      0,  0,  1,  LIST,           "Type %4d: %-17.17s", 0, 1023, gSpriteNames, NULL,               NO_DEFVAL },
    { NO,   1,      0,  1,  2,  NUMBER,         "RX ID: %-4d", 0, 1023, NULL, helperGetNextUnusedID },
    { NO,   1,      0,  2,  3,  NUMBER,         "TX ID: %-4d", 0, 1023, NULL, helperGetNextUnusedID },
    { NO,   1,      0,  3,  4,  LIST,           "State  %1d: %-3s", 0, 1, gBoolNames },
    { NO,   1,      0,  4,  5,  LIST,           "Cmd: %3d: %-16s", 0, 255, gCommandNames, helperPickIniMessage },

    { NO,   1,      0,  5,  0,  HEADER,         "Send when:" },
    { NO,   1,      0,  6,  6,  CHECKBOX,       "going ON" },
    { NO,   1,      0,  7,  7,  CHECKBOX,       "going OFF" },
    { NO,   1,      0,  8,  8,  NUMBER,         "busyTime = %-4d", 0, 4095 },
    { NO,   1,      0,  9,  9,  NUMBER,         "waitTime = %-4d", 0, 4095 },
    { NO,   1,      0,  10, 10, LIST,           "restState %1d: %-3s", 0, 1, gBoolNames },

    { NO,   1,      29, 0,  0,  HEADER,         "Trigger On:" },
    { NO,   1,      29, 1,  11, CHECKBOX,       "Push" },
    { NO,   1,      29, 2,  12, CHECKBOX,       "Vector" },
    { NO,   1,      29, 3,  13, CHECKBOX,       "Impact" },
    { NO,   1,      29, 4,  14, CHECKBOX,       "Pickup" },
    { NO,   1,      29, 5,  15, CHECKBOX,       "Touch" },
    { NO,   1,      29, 6,  16, CHECKBOX,       "Proximity" },
    { MO,   1,      29, 7,  17, CHECKBOX,       "Sees player" },
    { MO,   1,      29, 8,  18, CHECKBOX,       "Screen" },
    { MO,   1,      38, 8,  19, CHECKBOX,       "Aim" },

    { NO,   1,      20, 9,  0,  HEADER,         "Launch 1 2 3 4 5 S B C T" },
    { NO,   1,      27, 10, 20, CHECKBOX,       "", 0, 1, NULL, NULL, 1},
    { NO,   1,      29, 10, 21, CHECKBOX,       "", 0, 1, NULL, NULL, 1},
    { NO,   1,      31, 10, 22, CHECKBOX,       "", 0, 1, NULL, NULL, 1},
    { NO,   1,      33, 10, 23, CHECKBOX,       "", 0, 1, NULL, NULL, 1},
    { NO,   1,      35, 10, 24, CHECKBOX,       "", 0, 1, NULL, NULL, 1},
    { NO,   1,      37, 10, 25, CHECKBOX,       "", 0, 1, NULL, NULL, 1},
    { NO,   1,      39, 10, 26, CHECKBOX,       "", 0, 1, NULL, NULL, 1},
    { NO,   1,      41, 10, 27, CHECKBOX,       "", 0, 1, NULL, NULL, 1},
    { NO,   1,      43, 10, 28, CHECKBOX,       "", 0, 1, NULL, NULL, 1},

    { NO,   1,      45, 0,  0,  HEADER,         "Trigger Flags:  " },
    { NO,   1,      45, 1,  29, CHECKBOX,       "Decoupled" },
    { NO,   1,      45, 2,  30, CHECKBOX,       "1-shot" },
    { NO,   1,      45, 3,  31, CHECKBOX,       "Locked" },
    { NO,   1,      45, 4,  32, CHECKBOX,       "Interruptable" },
    { NO,   1,      45, 5,  33, CHECKBOX,       "Player only" },

    { NO,   1,      45, 6,  0,  HEADER,         "Data:           " },
    { NO,   1,      45, 7,  kSprDialogData1,    NUMBER,     "Data1", -32768, 32767, NULL, helperAuditSound },
    { NO,   1,      45, 8,  kSprDialogData2,    NUMBER,     "Data2", -32768, 32767, NULL, helperAuditSound },
    { NO,   1,      45, 9,  kSprDialogData3,    NUMBER,     "Data3", -32768, 32767, NULL, helperAuditSound },
    { NO,   1,      45, 10, kSprDialogData4,    NUMBER,     "Data4", -65536, 65535, NULL, helperAuditSound },

    { NO,   1,      62, 0,  0,  HEADER,         "Respawn:        " },
    { NO,   1,      62, 1,  38, LIST,           "When %1d: %-8.8s", 0, 3, gRespawnNames },

    { NO,   1,      62, 2,  0,  HEADER,         "Dude P D B A S T" },
    { MO,   1,      67, 3,  39, CHECKBOX,       "", 0, 1, NULL, NULL, 0},
    { MO,   1,      69, 3,  40, CHECKBOX,       "", 0, 1, NULL, NULL, 0},
    { MO,   1,      71, 3,  41, CHECKBOX,       "", 0, 1, NULL, NULL, 0},
    { MO,   1,      73, 3,  42, CHECKBOX,       "", 0, 1, NULL, NULL, 0},
    { MO,   1,      75, 3,  43, CHECKBOX,       "", 0, 1, NULL, NULL, 0},
    { MO,   1,      77, 3,  44, CHECKBOX,       "", 0, 1, NULL, NULL, 1},

    { NO,   1,      62, 5,  0,  HEADER,         "Miscellaneous:  " },
    { NO,   1,      62, 6,  45, LIST,           "Key:  %1d %-8.8s", 0, 7, gKeyItemNames },
    { NO,   1,      62, 7,  46, LIST,           "Wave: %1d %-8.8s", 0, 3, gBusyNames },
    { NO,   1,      62, 8,  47, NUMBER,         "Hi-tag: %-8d",  -32768, 32767, NULL,  helperSetFlags },
    { NO,   1,      62, 9,  48, NUMBER,         "Lock msg:  %-5d", 0, 255, NULL, helperPickIniMessage },
    { NO,   1,      62, 10, 49, NUMBER,         "Drop item: %-5d", 0, 199, NULL, helperPickItemTile },

    { NO,   1,      0,  0,  0,  CONTROL_END },
};

DIALOG_ITEM dlgSprite[] =
{
    { NO,   1,      0,  0,  0,  HEADER,         "General:" },
    { NO,   1,      0,  1,  1,  NUMBER,         "X-coordinate..: %d",       -13421721,          13421722,           NULL,   NULL,               NO_DEFVAL },
    { NO,   1,      0,  2,  2,  NUMBER,         "Y-coordinate..: %d",       -13421721,          13421722,           NULL,   NULL,               NO_DEFVAL },
    { NO,   1,      0,  3,  3,  NUMBER,         "Z-coordinate..: %d",       -13421721,          13421722,           NULL,   NULL,               NO_DEFVAL },
    { NO,   1,      0,  4,  4,  NUMBER,         "Sectnum.......: %d",       -1,                 kMaxSectors-1,      NULL,   NULL,               NO_DEFVAL },
    { NO,   1,      0,  5,  5,  NUMBER,         "Statnum.......: %d",       0,                  kMaxStatus-1,       NULL,   NULL,               0         },
    { NO,   1,      0,  6,  6,  NUMBER,         "Hi-tag........: %d",       -32768,             32767,              NULL,   helperSetFlags,     0         },
    { NO,   1,      0,  7,  7,  NUMBER,         "Lo-tag........: %d",       -32768,             32767,              NULL,   NULL,               0         },
    { NO,   1,      0,  8,  8,  NUMBER,         "Clipdist......: %d",       0,                  255,                NULL,   NULL,               32        },
    { NO,   0,      0,  9,  9,  NUMBER,         "Extra.........: %d",       -1,                 kMaxXSprites - 1,   NULL,   NULL,               -1        },


    { NO,   1,      24, 1,  0,  HEADER,         "Appearance:" },
    { NO,   1,      24, 2,  10, NUMBER,         "Tilenum.......: %d",       0,                  kMaxTiles - 1,      NULL,   NULL,               NO_DEFVAL },
    { NO,   1,      24, 3,  11, NUMBER,         "Shade.........: %d",       -127,               128,                NULL,   NULL,               NO_DEFVAL },
    { NO,   1,      24, 4,  12, NUMBER,         "Palookup......: %d",       0,                  kPluMax - 1,        NULL,   NULL,               NO_DEFVAL },
    { NO,   1,      24, 5,  13, NUMBER,         "X-repeat......: %d",       0,                  255,                NULL,   NULL,               NO_DEFVAL },
    { NO,   1,      24, 6,  14, NUMBER,         "Y-repeat......: %d",       0,                  255,                NULL,   NULL,               NO_DEFVAL },
    { NO,   1,      24, 7,  15, NUMBER,         "X-offset......: %d",       -128,               127,                NULL,   NULL,               0 },
    { NO,   1,      24, 8,  16, NUMBER,         "Y-offset......: %d",       -128,               127,                NULL,   NULL,               0 },
    { NO,   1,      24, 9,  17, NUMBER,         "Slope.........: %d",       -32768,             32767,              NULL,   NULL,               0 },

    { NO,   1,      46, 1,  0,  HEADER,         "Miscellaneous:" },
    { NO,   1,      46, 2,  18, NUMBER_HEX,     "Cstat flags:....: 0x%0X", -32768,              32767,              NULL,   helperSetFlags,     kSprOrigin },
    { NO,   1,      46, 3,  19, NUMBER,         "Detail..........: %d",     0,                  4,                  NULL,   NULL,               0 },
    { NO,   1,      46, 4,  20, NUMBER,         "Angle...........: %d",     -32768,             32767,              NULL,   NULL,               NO_DEFVAL },
    { NO,   0,      46, 5,  21, NUMBER,         "X-velocity......: %d",     -13421721,          13421728,           NULL,   NULL,               -1 },
    { NO,   0,      46, 6,  22, NUMBER,         "Y-velocity......: %d",     -13421721,          13421728,           NULL,   NULL,               NO_DEFVAL },
    { NO,   0,      46, 7,  23, NUMBER,         "Z-velocity......: %d",     -13421721,          13421728,           NULL,   NULL,               NO_DEFVAL },
    { NO,   0,      46, 8,  24, NUMBER,         "Owner...........: %d",     -32768,             32767,              NULL,   NULL,               -1 },

    { NO,   1,      0,  0,  0,  CONTROL_END },
};

DIALOG_ITEM dlgXWall[] =
{
    { NO,   1,      0,  0,  kWallType,          LIST,       "Type %4d: %-18.18s", 0, 1023, gWallNames, NULL,               NO_DEFVAL },
    { NO,   1,      0,  1,  kWallRX,            NUMBER,     "RX ID: %4d", 0, 1023, NULL, helperGetNextUnusedID },
    { NO,   1,      0,  2,  kWallTX,            NUMBER,     "TX ID: %4d", 0, 1023, NULL, helperGetNextUnusedID },
    { NO,   1,      0,  3,  kWallState,         LIST,       "State %1d: %-3.3s", 0, 1, gBoolNames },
    { NO,   1,      0,  4,  kWallCmd,           LIST,       "Cmd: %3d: %-18.18s", 0, 255, gCommandNames, helperPickIniMessage },

    { NO,   1,      0,  5,  0,                  HEADER,     "Send when:" },
    { NO,   1,      0,  6,  kWallGoingOn,       CHECKBOX,   "going ON" },
    { NO,   1,      0,  7,  kWallGoingOff,      CHECKBOX,   "going OFF" },
    { NO,   1,      0,  8,  kWallBusyTime,      NUMBER,     "busyTime = %4d", 0, 4095 },
    { NO,   1,      0,  9,  kWallWaitTime,      NUMBER,     "waitTime = %4d", 0, 4095 },
    { NO,   1,      0,  10, kWallRestState,     LIST,       "restState %1d: %-3.3s", 0, 1, gBoolNames },

    { NO,   1,      30, 0,  0,                  HEADER,     "Trigger On:" },
    { NO,   1,      30, 1,  kWallTrPush,        CHECKBOX,   "Push" },
    { NO,   1,      30, 2,  kWallTrVector,      CHECKBOX,   "Vector" },
    { MO,   1,      30, 3,  kWallTrTouch,       CHECKBOX,   "Touch" },


    { NO,   1,      30, 5,  kWallKey,           LIST,       "Key: %1d %-7.7s", 0, 7, gKeyItemNames },
    { NO,   1,      30, 7,  kWallPanX,          NUMBER,     "panX = %4d", -128, 127, NULL, helperPreviewFX },
    { NO,   1,      30, 8,  kWallPanY,          NUMBER,     "panY = %4d", -128, 127, NULL, helperPreviewFX },
    { NO,   1,      30, 9,  kWallPanAlways,     CHECKBOX,   "always", 0, 1, NULL, helperPreviewFX },

    { NO,   1,      48, 0,  0,                  HEADER,     "Trigger Flags:" },
    { NO,   1,      48, 1,  kWallDecoupled,     CHECKBOX,   "Decoupled" },
    { NO,   1,      48, 2,  kWallOnce,          CHECKBOX,   "1-shot" },
    { NO,   1,      48, 3,  kWallLocked,        CHECKBOX,   "Locked" },
    { NO,   1,      48, 4,  kWallInterrupt,     CHECKBOX,   "Interruptable" },
    { NO,   1,      48, 5,  kWallLockout,       CHECKBOX,   "Player only" },

    { NO,   1,      48, 7,  0,                  HEADER,     "Data:         " },
    { NO,   1,      48, 8,  kWallData,          NUMBER,     "Data", -65536, 65535, NULL, helperAuditSound },

    { NO,   1,      0,  0,  0,  CONTROL_END },
};

DIALOG_ITEM dlgWall[] =
{
    { NO,   1,      0,  0,  0,  HEADER,         "General:" },
    { NO,   0,      0,  1,  1,  NUMBER,         "X-coordinate: %d",         -13421721,              13421722,           NULL,   NULL,               NO_DEFVAL },
    { NO,   0,      0,  2,  2,  NUMBER,         "Y-coordinate: %d",         -13421721,              13421722,           NULL,   NULL,               NO_DEFVAL },
    { NO,   0,      0,  3,  3,  NUMBER,         "Point2......: %d",         0,                      kMaxWalls - 1,      NULL,   NULL,               NO_DEFVAL },
    { NO,   0,      0,  4,  4,  NUMBER,         "Sector......: %d",         0,                      kMaxSectors - 1,    NULL,   NULL,               NO_DEFVAL },
    { NO,   1,      0,  5,  5,  NUMBER,         "Next wall...: %d",         -1,                     kMaxWalls - 1,      NULL,   helperFindNextSide, NO_DEFVAL },
    { NO,   1,      0,  6,  6,  NUMBER,         "Next sector.: %d",         -1,                     kMaxSectors - 1,    NULL,   helperFindNextSide, NO_DEFVAL },
    { NO,   1,      0,  7,  7,  NUMBER,         "Hi-tag......: %d",         -32768,                 32767,              NULL,   helperSetFlags,     0 },
    { NO,   1,      0,  8,  8,  NUMBER,         "Lo-tag......: %d",         -32768,                 32767,              NULL,   NULL,               0 },
    { NO,   0,      0,  9,  9,  NUMBER,         "Extra.......: %d",         -32768,                 kMaxXWalls - 1,     NULL,   NULL,              -1 },

    { NO,   1,      22, 1,  0,  HEADER,         "Appearance:" },
    { NO,   1,      22, 2,  10, NUMBER,         "Tilenum.....: %d",         0,                      kMaxTiles - 1,      NULL,   NULL,               NO_DEFVAL },
    { NO,   1,      22, 3,  11, NUMBER,         "Mask tilenum: %d",         0,                      kMaxTiles - 1,      NULL,   NULL,               NO_DEFVAL },
    { NO,   1,      22, 4,  12, NUMBER,         "Shade.......: %d",         -128,                   127,                NULL,   NULL,               NO_DEFVAL },
    { NO,   1,      22, 5,  13, NUMBER,         "Palookup....: %d",         0,                      kPluMax - 1,        NULL,   NULL,               NO_DEFVAL },
    { NO,   1,      22, 6,  14, NUMBER,         "X-repeat....: %d",         0,                      255,                NULL,   NULL,               NO_DEFVAL },
    { NO,   1,      22, 7,  15, NUMBER,         "Y-repeat....: %d",         0,                      255,                NULL,   NULL,               NO_DEFVAL },
    { NO,   1,      22, 8,  16, NUMBER,         "X-panning...: %d",         0,                      255,                NULL,   NULL,               NO_DEFVAL },
    { NO,   1,      22, 9,  17, NUMBER,         "Y-panning...: %d",         0,                      255,                NULL,   NULL,               NO_DEFVAL },


    { NO,   1,      46, 1,  0,  HEADER,         "Miscellaneous:" },
    { NO,   1,      46, 2,  18, NUMBER_HEX,     "Cstat flags:....: 0x%0X",  -32768,         32767,              NULL,   helperSetFlags,             0 },
    { NO,   0,      46, 3,  19, NUMBER,         "Angle...........: %d",     0,              2048,               NULL,   NULL,                       NO_DEFVAL },
    { NO,   0,      46, 4,  20, NUMBER,         "Pixel length....: %d",     0,              0x800000,           NULL,   NULL,                       NO_DEFVAL },
    { NO,   0,      46, 5,  21, NUMBER,         "Pixel height....: %d",     0,              0x800000,           NULL,   NULL,                       NO_DEFVAL },

    { NO,   1,      0,  0,  0,  CONTROL_END },
};

DIALOG_ITEM dlgXSectorFX[] =
{
    { NO,   1,      0,  0,  0,  HEADER,     "Lighting:" },
    { NO,   1,      0,  1,  1,  LIST,       "Wave: %1d %-8s",       0,      11,         gWaveNames,     helperPreviewFX },
    { NO,   1,      0,  2,  2,  NUMBER,     "Amplitude: %+3d",      -128,   127,        NULL,           helperPreviewFX },
    { NO,   1,      0,  3,  3,  NUMBER,     "Frequency: %3d",       0,      255,        NULL,           helperPreviewFX },
    { NO,   1,      0,  4,  4,  NUMBER,     "Phase:     %3d",       0,      255,        NULL,           helperPreviewFX },
    { NO,   1,      0,  5,  5,  CHECKBOX,   "Floor",                0,      1,          NULL,           helperPreviewFX },
    { NO,   1,      0,  6,  6,  CHECKBOX,   "Ceiling",              0,      1,          NULL,           helperPreviewFX },
    { NO,   1,      0,  7,  7,  CHECKBOX,   "Walls",                0,      1,          NULL,           helperPreviewFX },
    { NO,   1,      0,  8,  8,  CHECKBOX,   "Always",               0,      1,          NULL,           helperPreviewFX },

    { NO,   1,      18, 0,  0,  HEADER,     "More Lighting:" },
    { NO,   1,      18, 1,  9,  CHECKBOX,   "Colored lights",       0,      1,          NULL,           helperPreviewFX },
    { NO,   1,      18, 2,  10, NUMBER,     "Ceiling pal: %2d",     0,      15,         NULL,           helperPreviewFX },
    { NO,   1,      18, 3,  11, NUMBER,     "Floor   pal: %2d",     0,      15,         NULL,           helperPreviewFX },

    { NO,   1,      37, 0,  0,  HEADER,     "Motion FX:" },
    { NO,   1,      37, 1,  12, NUMBER,     "Speed: %-4d",          0,      255,        NULL,           helperPreviewFX },
    { NO,   1,      37, 2,  13, NUMBER,     "Angle: %-4d",          0,      kAngMask,   NULL,           helperPreviewFX },
    { NO,   1,      37, 3,  14, CHECKBOX,   "Pan floor",            0,      1,          NULL,           helperPreviewFX },
    { NO,   1,      37, 4,  15, CHECKBOX,   "Pan ceiling",          0,      1,          NULL,           helperPreviewFX },
    { NO,   1,      37, 5,  16, CHECKBOX,   "Always",               0,      1,          NULL,           helperPreviewFX },
    { NO,   1,      37, 6,  17, CHECKBOX,   "Drag",                 0,      1,          NULL,           helperPreviewFX },

    { NO,   1,      37, 8,  18, NUMBER,     "Wind vel: %-4d",       0,      1023,       NULL,           helperPreviewFX },
    { NO,   1,      37, 9,  19, NUMBER,     "Wind ang: %-4d",       0,      kAngMask,   NULL,           helperPreviewFX },
    { NO,   1,      37, 10, 20, CHECKBOX,   "Wind always",          0,      1,          NULL,           helperPreviewFX },

    { NO,   1,      55, 0,  0,  HEADER,     "Continuous motion:" },
    { NO,   1,      55, 1,  21, NUMBER,     "Z-range: %-2d",        0,      31,         NULL,           helperPreviewFX },
    { NO,   1,      55, 2,  22, NUMBER,     "Theta: %-4d",          0,      2047,       NULL,           helperPreviewFX },
    { NO,   1,      55, 3,  23, NUMBER,     "Speed: %-4d",          -2048,  2047,       NULL,           helperPreviewFX },
    { NO,   1,      55, 4,  24, CHECKBOX,   "Always",               0,      1,          NULL,           helperPreviewFX },
    { NO,   1,      55, 5,  25, CHECKBOX,   "Bob floor",            0,      1,          NULL,           helperPreviewFX },
    { NO,   1,      55, 6,  26, CHECKBOX,   "Bob ceiling",          0,      1,          NULL,           helperPreviewFX },
    { NO,   1,      55, 7,  27, CHECKBOX,   "Rotate",               0,      1,          NULL,           helperPreviewFX },
    { NO,   1,      55, 9,  28, NUMBER,     "Damage type: %-1d",    0,      7,          NULL,           helperPreviewFX },
    
    { NO,   1,      0,  0,  0,  CONTROL_END },
};


DIALOG_ITEM dlgXSector[] =
{
    { NO,   1,      0,  0,  kSectType,          LIST,       "Type %4d: %-16.16s", 0, 1023, gSectorNames, NULL,               NO_DEFVAL },
    { NO,   1,      0,  1,  kSectRX,            NUMBER,     "RX ID: %4d", 0, 1023, NULL, helperGetNextUnusedID },
    { NO,   1,      0,  2,  kSectTX,            NUMBER,     "TX ID: %4d", 0, 1023, NULL, helperGetNextUnusedID },
    { NO,   1,      0,  3,  kSectState,         LIST,       "State %1d: %-3.3s", 0, 1, gBoolNames },
    { NO,   1,      0,  4,  kSectCmd,           LIST,       "Cmd: %3d: %-16.16s", 0, 255, gCommandNames, helperPickIniMessage },

    { NO,   1,      0,  5,  0,                  HEADER,     "Trigger Flags:" },
    { NO,   1,      0,  6,  kSectDecoupled,     CHECKBOX,   "Decoupled" },
    { NO,   1,      0,  7,  kSectOnce,          CHECKBOX,   "1-shot" },
    { NO,   1,      0,  8,  kSectLocked,        CHECKBOX,   "Locked" },
    { NO,   1,      0,  9,  kSectInterrupt,     CHECKBOX,   "Interruptable" },
    { NO,   1,      0,  10, kSectLockout,       CHECKBOX,   "Player only" },

    { NO,   1,      28, 0,  0,                  HEADER,     "OFF->ON:" },
    { NO,   1,      28, 1,  kSectGoingOn,       CHECKBOX,   "send at ON" },
    { NO,   1,      28, 2,  kSectBusyTimeOff,   NUMBER,     "busyTime   = %3d", 0, 4095 },
    { NO,   1,      28, 3,  kSectBusyWaveOff,   LIST,       "Wave: %1d %-8.8s", 0, 3, gBusyNames },
    { NO,   1,      28, 4,  kSectWaitOff,       CHECKBOX,   "" },
    { NO,   1,      30, 4,  kSectWaitTimeOff,   NUMBER,     "waitTime = %3d", 0, 4095 },

    { NO,   1,      28, 6,  0,                  HEADER,     "ON->OFF:" },
    { NO,   1,      28, 7,  kSectGoingOff,      CHECKBOX,   "send at OFF" },
    { NO,   1,      28, 8,  kSectBusyTimeOn,    NUMBER,     "busyTime   = %3d", 0, 4095 },
    { NO,   1,      28, 9,  kSectBusyWaveOn,    LIST,       "Wave: %1d %-8.8s", 0, 3, gBusyNames },
    { NO,   1,      28, 10, kSectWaitOn,        CHECKBOX,   "" },
    { NO,   1,      30, 10, kSectWaitTimeOn,    NUMBER,     "waitTime = %3d", 0, 4095 },

    { NO,   1,      47, 0,  0,                  HEADER,     "Trigger On:    " },
    { NO,   1,      47, 1,  kSectTrPush,        CHECKBOX,   "Push" },
    { NO,   1,      47, 2,  kSectTrWPush,       CHECKBOX,   "WallPush" },
    { NO,   1,      47, 3,  kSectTrEnter,       CHECKBOX,   "Enter" },
    { NO,   1,      47, 4,  kSectTrExit,        CHECKBOX,   "Exit" },

    { NO,   1,      47, 6,  0,                  HEADER,     "Sound:         " },
    { NO,   1,      47, 7,  kSectSndOffOn,      NUMBER,     "Off->On : %5d", -32768, 32767, NULL, helperAuditSound },
    { NO,   1,      47, 8,  kSectSndOffStop,    NUMBER,     "Stopping: %5d", -32768, 32767, NULL, helperAuditSound },
    { NO,   1,      47, 9,  kSectSndOnOff,      NUMBER,     "On->Off : %5d", -32768, 32767, NULL, helperAuditSound },
    { NO,   1,      47, 10, kSectSndOnStop,     NUMBER,     "Stopping: %5d", -65536, 65535, NULL, helperAuditSound },

    { NO,   1,      65, 0,  kSectKey,           LIST,       "Key:   %1d %-7.7s", 0, 7, gKeyItemNames },
    { NO,   1,      65, 1,  kSectDepth,         LIST,       "Depth: %1d %-7.7s", 0, 7, gDepthNames },
    { NO,   1,      65, 3,  kSectUwater,        CHECKBOX,   "Underwater" },
    { NO,   1,      65, 4,  kSectCrush,         CHECKBOX,   "Crush" },

    { NO,   1,      65, 6,  0,                  HEADER,     "Data:         " },
    { NO,   1,      65, 7,  kSectData,          NUMBER,     "Data", 0, 32767, NULL, helperXSectorSetData },
    { NO,   1,      65, 10, kSectFX,            DIALOG,     "FX...",  0, 0, NULL, helperDoSectorFXDialog },
    { NO,   1,      0,  0,  0,                  CONTROL_END },
};

DIALOG_ITEM dlgSector[] =
{
    { NO,   1,      0,  0,  0,  HEADER,         "General:" },
    { NO,   0,      0,  1,  1,  NUMBER,         "Total walls..: %d",        0,                  kMaxWalls - 1,      NULL,   NULL,               NO_DEFVAL },
    { NO,   1,      0,  2,  2,  NUMBER,         "First wall...: %d",        0,                  kMaxWalls - 1,      NULL,   NULL,               NO_DEFVAL },
    { NO,   0,      0,  3,  3,  NUMBER,         "Total sprites: %d",        0,                  kMaxSprites - 1,    NULL,   NULL,               NO_DEFVAL },
    { NO,   0,      0,  4,  4,  NUMBER,         "First sprite : %d",        -1,                 kMaxSprites - 1,    NULL,   NULL,               NO_DEFVAL },
    { NO,   1,      0,  5,  5,  NUMBER,         "Hi-tag.......: %d",        -32768,             32767,              NULL,   helperSetFlags,     0 },
    { NO,   1,      0,  6,  6,  NUMBER,         "Lo-tag.......: %d",        -32768,             32767,              NULL,   NULL,               0 },
    { NO,   1,      0,  7,  7,  NUMBER,         "Visibility...: %d",        0,                  255,                NULL,   NULL,               0 },
    { NO,   0,      0,  8,  8,  NUMBER,         "Extra........: %d",        -32768,             kMaxXSectors - 1,   NULL,   NULL,              -1 },

    { NO,   1,      22, 1,  0,  HEADER,         "Ceiling settings:" },
    { NO,   1,      22, 2,  9,  NUMBER,         "Tilenum......: %d",        0,                  kMaxTiles - 1,      NULL,   NULL,               NO_DEFVAL },
    { NO,   1,      22, 3,  10, NUMBER,         "Shade........: %d",        -128,               127,                NULL,   NULL,               NO_DEFVAL },
    { NO,   1,      22, 4,  11, NUMBER,         "Palookup.....: %d",        0,                  kPluMax - 1,        NULL,   NULL,               NO_DEFVAL },
    { NO,   1,      22, 5,  12, NUMBER,         "X-panning....: %d",        0,                  255,                NULL,   NULL,               NO_DEFVAL },
    { NO,   1,      22, 6,  13, NUMBER,         "Y-panning....: %d",        0,                  255,                NULL,   NULL,               NO_DEFVAL },
    { NO,   1,      22, 7,  14, NUMBER,         "Slope........: %d",        -32768,             32767,              NULL,   NULL,               0 },
    { NO,   1,      22, 8,  15, NUMBER,         "Z-coordinate.: %d",        -13421721,          13421722,           NULL,   NULL,               NO_DEFVAL },
    { NO,   1,      22, 9,  16, NUMBER_HEX,     "Cstat flags:.: 0x%0X",     -32768,             32767,              NULL,   helperSetFlags,     0 },


    { NO,   1,      48, 1,  0,  HEADER,         "Floor settings:" },
    { NO,   1,      48, 2,  17, NUMBER,         "Tilenum......: %d",        0,                  kMaxTiles - 1,      NULL,   NULL,               NO_DEFVAL },
    { NO,   1,      48, 3,  18, NUMBER,         "Shade........: %d",        -128,               127,                NULL,   NULL,               NO_DEFVAL },
    { NO,   1,      48, 4,  19, NUMBER,         "Palookup.....: %d",        0,                  kPluMax - 1,        NULL,   NULL,               NO_DEFVAL },
    { NO,   1,      48, 5,  20, NUMBER,         "X-panning....: %d",        0,                  255,                NULL,   NULL,               NO_DEFVAL },
    { NO,   1,      48, 6,  21, NUMBER,         "Y-panning....: %d",        0,                  255,                NULL,   NULL,               NO_DEFVAL },
    { NO,   1,      48, 7,  22, NUMBER,         "Slope........: %d",        -32768,             32767,              NULL,   NULL,               0 },
    { NO,   1,      48, 8,  23, NUMBER,         "Z-coordinate.: %d",        -13421721,          13421722,           NULL,   NULL,               NO_DEFVAL },
    { NO,   1,      48, 9,  24, NUMBER_HEX,     "Cstat flags:.: 0x%0X",     -32768,             32767,              NULL,   helperSetFlags,     0 },

    { NO,   1,      0,  0,  0,  CONTROL_END },
};

DIALOG_ITEM dlgFlagsPicker[] =
{
    { NO,   1,      1,  0,  0,  HEADER,         "Flags picker",             0,          1,          NULL,               NULL,               NO_DEFVAL },
    { NO,   1,      1,  2,  1,  CHECKBOX,       "0x0001 (1)",               0,          1,          NULL,               NULL,               NO_DEFVAL },
    { NO,   1,      1,  3,  2,  CHECKBOX,       "0x0002 (2)",               0,          1,          NULL,               NULL,               NO_DEFVAL },
    { NO,   1,      1,  4,  3,  CHECKBOX,       "0x0004 (4)",               0,          1,          NULL,               NULL,               NO_DEFVAL },
    { NO,   1,      1,  6,  4,  CHECKBOX,       "0x0008 (8)",               0,          1,          NULL,               NULL,               NO_DEFVAL },
    { NO,   1,      1,  7,  5,  CHECKBOX,       "0x0010 (16)",              0,          1,          NULL,               NULL,               NO_DEFVAL },
    { NO,   1,      1,  8,  6,  CHECKBOX,       "0x0020 (32)",              0,          1,          NULL,               NULL,               NO_DEFVAL },

    { NO,   1,      20, 2,  7,  CHECKBOX,       "0x0040 (64)",              0,          1,          NULL,               NULL,               NO_DEFVAL },
    { NO,   1,      20, 3,  8,  CHECKBOX,       "0x0080 (128)",             0,          1,          NULL,               NULL,               NO_DEFVAL },
    { NO,   1,      20, 4,  9,  CHECKBOX,       "0x0100 (256)",             0,          1,          NULL,               NULL,               NO_DEFVAL },

    { NO,   1,      20, 6,  10, CHECKBOX,       "0x0200 (512)",             0,          1,          NULL,               NULL,               NO_DEFVAL },
    { NO,   1,      20, 7,  11, CHECKBOX,       "0x0400 (1024)",            0,          1,          NULL,               NULL,               NO_DEFVAL },
    { NO,   1,      20, 8,  12, CHECKBOX,       "0x0800 (2048)",            0,          1,          NULL,               NULL,               NO_DEFVAL },

    { NO,   1,      40, 2,  13, CHECKBOX,       "0x1000 (4096)",            0,          1,          NULL,               NULL,               NO_DEFVAL },
    { NO,   1,      40, 3,  14, CHECKBOX,       "0x2000 (8192)",            0,          1,          NULL,               NULL,               NO_DEFVAL },
    { NO,   1,      40, 4,  15, CHECKBOX,       "0x4000 (16384)",           0,          1,          NULL,               NULL,               NO_DEFVAL },
    { NO,   1,      40, 6,  16, CHECKBOX,       "0x8000 (32768)",           0,          1,          NULL,               NULL,               NO_DEFVAL },
    { NO,   1,      0,  0,  0,  CONTROL_END },

};

static DIALOG_INFO gDialogInfo[] =
{
    { OBJ_SPRITE,   dlgXSprite,     dlgXSpriteToDialog,     dlgDialogToXSprite,     gSearchStatNames[OBJ_SPRITE],   1 },
    { OBJ_WALL,     dlgXWall,       dlgXWallToDialog,       dlgDialogToXWall,       gSearchStatNames[OBJ_WALL],     kWallType, },
    { OBJ_SECTOR,   dlgXSector,     dlgXSectorToDialog,     dlgDialogToXSector,     gSearchStatNames[OBJ_SECTOR],   kSectType, },
    { OBJ_SECTOR,   dlgXSectorFX,   dlgXSectorFXToDialog,   dlgDialogToXSectorFX,   "SectorFX",                     -1, },
    { OBJ_NONE,     dlgSeqedit,     NULL,                   NULL,                   "SeqAnim",                      -1, },
};

DIALOG_INFO* GetDialogInfo(DIALOG_ITEM* pDlg, int nID = OBJ_NONE)
{
    int i = LENGTH(gDialogInfo);
    DIALOG_INFO* pEntry;

    while(--i >= 0)
    {
        pEntry = &gDialogInfo[i];
        if (pEntry->dialog == pDlg && (nID == OBJ_NONE || pEntry->objectType == nID))
            return pEntry;
    }

    return NULL;
}

int DIALOG_HANDLER::editStatus = 0;
IniFile* DIALOG_HANDLER::pHints = NULL;
DIALOG_HANDLER::DIALOG_HANDLER(MAPEDIT_HUD* pHud, DIALOG_ITEM* pItem)
{
    this->pFont     = pHud->GetFont(kHudFontCont);
    this->pDlg      = pItem;
    this->pHud      = pHud;

    DIALOG_ITEM* pCur = pDlg;
    while(pCur->type != CONTROL_END)
    {
        if (pCur->readyLabel)
            break; // dialog already initialized

        switch(pCur->type)
        {
            case HEADER:
                SetLabel(pCur, "%s", pCur->formatLabel);
                strupr(pCur->readyLabel);
                break;
            case LIST:
            case NUMBER:
            case NUMBER_HEX:
                break;
            case LABEL:
                pCur->readyLabel = (pCur->names) ? NULL : pCur->formatLabel;
                break;
            default:
                pCur->readyLabel = pCur->formatLabel;
                break;
        }

        if (pCur->readyLabel)
            pCur->readyLabelLen = strlen(pCur->readyLabel);

        pCur++;
    }

}

void DIALOG_HANDLER::Paint()
{
    DIALOG_ITEM* pCur = pDlg;
    while(pCur->type != CONTROL_END)
    {
        Paint(pCur, 0);
        pCur++;
    }
}

void DIALOG_HANDLER::Paint(DIALOG_ITEM* pItem, char focus)
{
    unsigned char fc = clr2std(kColorLightCyan);
    short bc = -1;
    
    if (pItem->defValue != NO_DEFVAL
        && pItem->value != pItem->defValue)
            fc = colorShade(clr2std(kColorYellow), 8);
    
    if (focus)
    {
        if (pItem->type == ELT_SELECTOR && pItem->selected)         fc = clr2std(kColorLightMagenta);
        else if (pItem->pHelpFunc)                                  fc = clr2std(kColorWhite);
        else                                                        fc = clr2std(kColorYellow);

        bc = clr2std(kColorBlack);

        // show hints while editing only
        if (editStatus && pHints)
            DrawHints(pItem);
    }
    else if (pItem->type == ELT_SELECTOR)
    {
        if (pItem->selected)
            bc = clr2std(kColorMagenta);
    }
    else if (pItem->type == HEADER)
    {
        fc = clr2std(kColorWhite);
        bc = clr2std(kColorGreen);
    }
    else if (!pItem->enabled)
    {
        fc = clr2std(kColorGrey20);
    }
    else if (pItem->flags > 0 && gMisc.showTypes != pItem->flags)
    {
        fc = clr2std(kColorCyan);
    }

    switch (pItem->type)
    {
        case LABEL:
            if (pItem->names)
                SetLabel(pItem, pItem->formatLabel, pItem->names[pItem->value]);

            PrintText(pItem, fc, bc);
            break;
        case NUMBER:
        case NUMBER_HEX:
            if (pDlg == dlgXSprite && irngok(pItem->tabGroup, kSprDialogData1, kSprDialogData4))
            {
                int nType = pDlg->value, maxRng = LENGTH(gSpriteDataNames);
                char** dataName = gSpriteDataNames[nType], *label;
                int longest = 5; int nData, i, j, k;

                nData = ((pItem->tabGroup - kSprDialogData4) + 4) - 1;
                if (!rngok(nType, 0, maxRng) || (label = dataName[nData]) == NULL)
                    label = pItem->formatLabel;

                // special case
                if (label[0] == kPrefixSpecial)
                {
                    DIALOG_ITEM* pCtrl;
                    switch (nType)
                    {
                        case 500: // data names depends on CMD type
                            for (pCtrl = pDlg; pCtrl->tabGroup != 5; pCtrl++);
                            for (j = 0; j < LENGTH(pCtrlDataNames); j++, label = pItem->formatLabel)
                            {
                                if (pCtrlDataNames[j].var1 != pCtrl->value) continue;
                                else if (!pCtrlDataNames[j].dataOvr[nData]) continue;
                                else label = pCtrlDataNames[j].dataOvr[nData];
                                break;
                            }

                            // get longest strlen from special array
                            if (j == LENGTH(pCtrlDataNames)) break;
                            for (k = 0; k < 4; k++)
                            {
                                if (!pCtrlDataNames[j].dataOvr[k]) continue;
                                if ((i = strlen(pCtrlDataNames[j].dataOvr[k])) > longest)
                                    longest = i;
                            }
                            break;
                    }
                }

                if (rngok(nType, 0, maxRng))
                {
                    for (i = 0; i < 4; i++)
                    {
                        if (dataName[i] == NULL) continue;
                        else if ((j = strlen(dataName[i])) > longest)
                            longest = j;
                    }
                }

                i = sprintf(buffer, "%-0.10s", label);
                if ((j = strlen(label)) < longest)
                {
                    k = ClipRange(longest - j, 0, 5);
                    memset(&buffer[i], 32, k);
                    i+=k;
                }

                sprintf(&buffer[i], ": %-6d", pItem->value);
            }
            else if (pDlg == dlgXWall && pItem->tabGroup == kWallData)
            {
                // get wall type
                DIALOG_ITEM *wallType = pDlg;
                int maxRng = LENGTH(gWallDataNames)-1;
                char* label = NULL;

                if (!irngok(wallType->value, 0, maxRng) || (label = gWallDataNames[wallType->value][0]) == NULL)
                {
                    label = pItem->formatLabel;
                    if (!focus)
                        fc = clr2std(kColorCyan);
                }

                sprintf(buffer, "%-0.11s: %-5d", label, pItem->value);

            }
            else if (pDlg == dlgXSector && pItem->tabGroup == kSectData)
            {
                // get sector type
                DIALOG_ITEM *sectType = pDlg;
                int maxRng = LENGTH(gSectorDataNames)-1;
                char* label = NULL;

                if (!irngok(sectType->value, 0, maxRng) || (label = gSectorDataNames[sectType->value][0]) == NULL)
                {
                    label = pItem->formatLabel;
                    if (!focus)
                        fc = clr2std(kColorCyan);
                }

                sprintf(buffer, "%-0.11s: %-5d", label, pItem->value);
            }
            else
            {
                sprintf(buffer, pItem->formatLabel, pItem->value);
            }
            SetLabel(pItem, buffer);
            PrintText(pItem, fc, bc);
            break;
        case LIST:
            SetLabel(pItem, pItem->formatLabel, pItem->value,
                (pItem->names[pItem->value]) ? pItem->names[pItem->value] : "<unnamed>");
            PrintText(pItem, fc, bc);
            break;
        case CHECKBOX:
        case ELT_SELECTOR:
            DrawCheckbox(pItem, fc, bc);
            break;
        default:
            PrintText(pItem, fc, bc);
            break;
    }
}

char DIALOG_HANDLER::Edit()
{
    int x1, x2, x3, x4, y1, y2, y3, y4, wh, hg;
    char tmp[16], upd = true, *label;
    BYTE key, ctrl, shift, alt;
    DIALOG_ITEM *pItem, *pCur;

    int nVal, i;
    RESHANDLE hFile;
    MOUSE mouse;
    keyClear();

    if (editStatus++ < 1)
    {
        // started editing
        if (pHints == NULL) // load hints for edit dialog
        {
            if ((hFile = gGuiRes.Lookup(kIniEditDialogHints, "INI")) != NULL)
                pHints = new IniFile((BYTE*)gGuiRes.Load(hFile), hFile->size);
        }
    }


    pHud->content.GetCoords(&x1, &y1, &x2, &y2);

    mouse.ChangeCursor(kBitmapMouseCursor);
    wh = mouse.cursor.width; hg = mouse.cursor.height >> 1;
    mouse.RangeSet(x1, y1, x2+wh, y2+hg);
    mouse.VelocitySet(40, 35, false);
    mouse.wheelDelay = 14;

    // focus on first item
    pCur = FirstItem();
    dassert(pCur != NULL);

    mouse.X = x1 + (pCur->x * pFont->ls);
    mouse.Y = y1 + (pCur->y * pFont->lh);

    while ( 1 )
    {
        if (upd || gForceRedraw)
        {
            switch(gNoTransluc)
            {
                case 0:
                    gfxFillBoxTrans(0, 0, xdim, ydim, clr2std(kColorCyan), kRSTransluc2);
                    gNoTransluc = 2;
                    break;
                case 1:
                    gNoTransluc = 0;
                    break;
            }
            
            pHud->DrawIt();

            Paint();
            Paint(pCur, true);
            mouse.Draw();
            
            gForceRedraw = 0;
        }

        mouse.Read();
        keyGetHelper(&key, &ctrl, &shift, &alt);
        handleevents();
        updateClocks();
        showframe();

        upd = (key || mouse.buttons || mouse.dX2 || mouse.dY2 || gNoTransluc == 0);
        if (!upd)
        {
            if (pCur->pHelpFunc)
                key = pCur->pHelpFunc(pDlg, pCur, key);
            
            continue;
        }
        
        if ((mouse.dY2 || mouse.dX2) && !keystatus[KEY_Q])
        {
            // find item to focus with mouse
            for (pItem = pDlg; pItem->type != CONTROL_END; pItem++)
            {
                if (CanAccess(pItem) && GetItemCoords(pItem, &x1, &y1, &x2, &y2))
                {
                    if (irngok(mouse.X, x1, x2) && irngok(mouse.Y, y1, y2))
                    {
                        pCur = pItem;
                        break;
                    }
                }
            }
        }
        
        if (mouse.buttons) // convert mouse buttons in keyboard scans
        {
            key = 0;

            if (mouse.wheel)
            {
                if (mouse.wheel == -1)
                {
                    if (keystatus[KEY_Q])   key = KEY_LEFT;
                    else if (ctrl || alt)   key = KEY_PAGEUP;
                    else if (shift)         key = KEY_PADPLUS;
                    else                    key = KEY_UP;
                }
                else
                {
                    if (keystatus[KEY_Q])   key = KEY_RIGHT;
                    else if (ctrl || alt)   key = KEY_PAGEDN;
                    else if (shift)         key = KEY_PADMINUS;
                    else                    key = KEY_DOWN;
                }
            }
            else if (mouse.press & 1)       key = KEY_SPACE;
            else if (mouse.press & 2)       pCur->value = 0;
            else if (mouse.press & 4)       key = KEY_F10;
        }
        
        if (pCur->pHelpFunc)
            key = pCur->pHelpFunc(pDlg, pCur, key);
        
        nVal = pCur->value;

        switch (key)
        {
            case KEY_ENTER:
            case KEY_PADENTER:
                BeepOk();
                // no break
            case KEY_ESC:
                gNoTransluc = 0;
                keystatus[key] = 0;
                sndKillAllSounds();
                sfxKillAllSounds();
                if (--editStatus <= 0 && pHints)
                    DELETE_AND_NULL(pHints);
                
                if (key == KEY_ESC)
                {
                    if (editStatus <= 0 && !gMisc.confirmObjEdit)
                    {
                        BeepOk();
                        return 1;
                    }
                    
                    return 0;
                }
                
                return 1;
            case KEY_TAB:
            case KEY_RIGHT:
                if (!shift)
                {
                    if ((pCur = NextItem(pCur)) == NULL) pCur = FirstItem();
                    continue;
                }
                // no break
            case KEY_LEFT:
                if ((pCur = PrevItem(pCur)) == NULL) pCur = LastItem();
                continue;
        }

        switch (pCur->type)
        {
            case NUMBER_HEX:
            case NUMBER:
            case LIST:
                switch (key)
                {
                    case KEY_DELETE:
                        nVal = 0;
                        break;
                    case KEY_PAGEUP:
                    case KEY_PADPLUS:
                    case KEY_UP:
                        if (pCur->type == NUMBER || pCur->type == NUMBER_HEX)
                        {
                            if (key == KEY_PAGEUP)
                            {
                                if (ctrl) nVal = pCur->maxValue;
                                else nVal = IncBy(nVal, (pCur->type == NUMBER_HEX) ? 16 : 10);
                            }
                            else
                            {
                                nVal++;
                            }

                            break;
                        }
                        else if (!ctrl)
                        {
                            do
                            {
                                nVal = IncBy(nVal, (key == KEY_PAGEUP) ? 5 : 1);
                                nVal = ClipHigh(nVal, pCur->maxValue);
                            }
                            while (nVal < pCur->maxValue && pCur->names[nVal] == NULL);
                            while (nVal >= pCur->minValue && pCur->names[nVal] == NULL)
                                nVal--;
                        }
                        else
                        {
                            nVal = pCur->maxValue;
                            while (nVal >= pCur->minValue && !pCur->names[nVal]) nVal--;
                        }
                        break;
                    case KEY_PAGEDN:
                    case KEY_PADMINUS:
                    case KEY_DOWN:
                        if (pCur->type == NUMBER || pCur->type == NUMBER_HEX)
                        {
                            if (key == KEY_PAGEDN)
                            {
                                if (ctrl) nVal = pCur->minValue;
                                else nVal = DecBy(nVal, (pCur->type == NUMBER_HEX) ? 16 : 10);
                            }
                            else
                            {
                                nVal--;
                            }
                        }
                        else if (!ctrl)
                        {
                            do
                            {
                                nVal = DecBy(nVal, (key == KEY_PAGEDN) ? 5 : 1);
                                nVal = ClipLow(nVal, pCur->minValue);
                            }
                            while (nVal >= pCur->minValue && pCur->names[nVal] == NULL);
                            while (nVal < pCur->maxValue && pCur->names[nVal] == NULL)
                                nVal++;
                        }
                        else
                        {
                            nVal = pCur->minValue;
                            while (nVal <= pCur->maxValue && pCur->names[nVal] == NULL) nVal++;
                        }
                        break;
                    case KEY_MINUS:
                        if (pCur->minValue >= 0) break;
                        else if (!nVal) nVal = -1;
                        sprintf(tmp, "%d", (nVal > 0) ? -nVal : nVal);
                        nVal = atoi(tmp);
                        break;
                    case KEY_PLUS:
                        if (pCur->maxValue < 0) break;
                        sprintf(tmp, "%d", abs(nVal));
                        nVal = atoi(tmp);
                        break;
                    case KEY_BACKSPACE:
                        if (pCur->type == NUMBER_HEX)
                        {
                            if ((i = sprintf(tmp, "%x", nVal)) > 1) tmp[i-1] = '\0';
                            else tmp[0] = '\0';
                            nVal = strtol(tmp, NULL, 16);
                        }
                        else
                        {
                            if ((i = sprintf(tmp, "%d", nVal)) > 1) tmp[i-1] = '\0';
                            else tmp[0] = '\0';
                            nVal = atoi(tmp);
                        }
                        break;
                    default:
                        key = toupper(keyAscii[key]);
                        if (pCur->type == NUMBER_HEX)
                        {
                            if (irngok(key, '0', '9') || irngok(key, 'A', 'F'))
                            {
                                i = 0;
                                if (!irngok(pCur->maxValue, 0, 15))
                                    i += sprintf(tmp, "%X", nVal);

                                sprintf(&tmp[i], "%c", key);
                                nVal = strtol(tmp, NULL, 16);
                            }
                        }
                        else if (irngok(key, '0', '9'))
                        {
                            i = 0;
                            if (!irngok(pCur->maxValue, 0, 9))
                                i += sprintf(tmp, "%d", nVal);

                            sprintf(&tmp[i], "%c", key);
                            nVal = atoi(tmp);
                        }
                        break;
                }
                pCur->value = ClipRange(nVal, pCur->minValue, pCur->maxValue);
                break;
            case CHECKBOX:
            case ELT_SELECTOR:
                switch (key)
                {
                    case KEY_SPACE:
                    case KEY_BACKSPACE:
                    case KEY_DELETE:
                        if (pCur->type == CHECKBOX) pCur->value = !pCur->value;
                        else pCur->selected = !pCur->selected;
                        break;
                }
                break;
        }
    }
}

DIALOG_ITEM* DIALOG_HANDLER::NextItem(DIALOG_ITEM* pItem)
{
    if (pItem->type != CONTROL_END)
    {
        while(pItem->type != CONTROL_END)
        {
            pItem++;
            if (CanAccess(pItem))
                return pItem;
        }
    }

    return NULL;
}

DIALOG_ITEM* DIALOG_HANDLER::PrevItem(DIALOG_ITEM* pItem)
{
    if (pItem != pDlg)
    {
        while(pItem != pDlg)
        {
            pItem--;
            if (CanAccess(pItem))
                return pItem;
        }
    }

    return NULL;
}

DIALOG_ITEM* DIALOG_HANDLER::FirstItem()
{
    DIALOG_ITEM* pItem = pDlg;
    while(pItem->type != CONTROL_END)
    {
        if (CanAccess(pItem))
            return pItem;

        pItem++;
    }

    return NULL;
}

DIALOG_ITEM* DIALOG_HANDLER::LastItem(DIALOG_ITEM* pItem)
{
    DIALOG_ITEM* pRetn = NULL;

    if (!pItem)
        pItem = pDlg;

    while(pItem->type != CONTROL_END)
    {
        if (CanAccess(pItem))
            pRetn = pItem;

        pItem++;
    }

    return pRetn;
}

void DIALOG_HANDLER::DrawHints(DIALOG_ITEM* pItem)
{
    if (!pDlg || !pItem || !pHints)
        return;

    char buf1[256], buf2[32], buf3[32], typeHint, *tmp = NULL;
    ROMFONT* pFont = pHud->GetFont(kHudFontStat);
    DIALOG_INFO* pInfo = GetDialogInfo(pDlg);
    int x1, x2, y1, y2, wh, i, l = 0;
    char bg = clr2std(kColorGrey27);
    char fg = clr2std(kColorGrey17);

    if (!pInfo || !pInfo->pHintGroup)
        return;

    typeHint = (pInfo->objectTypeHintID == pItem->tabGroup);
    sprintf(buf3, "%d", (typeHint) ? pDlg->value : pItem->tabGroup - 1);
    sprintf(buf1, (typeHint) ? "Type" : "Dialog");
    sprintf(buf2, "Hints.%s.%s", buf1, pInfo->pHintGroup);

    if (isempty(tmp = pHints->GetKeyString(buf2, buf3, NULL)))
    {
        sprintf(buf2, "Hints.%s.Shared", buf1);
        tmp = pHints->GetKeyString(buf2, buf3, "<no information found>");
    }

    gfxSetColor(bg);
    pHud->bottom.GetCoords(&x1, &y1, &x2, &y2);
    gfxFillBox(x1+1, y1+1, x2-1, y2-1);
    wh = x2-x1;

    i = wh/pFont->ls;
    if (pItem->selected)
        l += sprintf(&buf1[l], "*SEL* - ");

    if ((l += sprintf(&buf1[l], "%0.255s", tmp)) >= i)
        buf1[i] = 0, l = i;

    pHud->CenterText(&x1, &y1, x2-x1, l, y2-y1, pFont);
    printextShadow(x1, y1, fg, buf1, pFont);
}

void DIALOG_HANDLER::DrawCheckbox(DIALOG_ITEM* pItem, char fc, short bc)
{
    int x1, y1, x2, y2, x3, y3, x4, y4, a;
    if (!GetItemCoords(pItem, &x1, &y1, &x2, &y2))
        return;

    if (bc >= 0)
    {
        gfxSetColor((char)bc);
        gfxFillBox(x1, y1, x2, y2);
    }

    if (pFont->ls != pFont->lh)
    {
        a = (pFont->ls+pFont->lh)>>1;
        y3 = y1+((pFont->lh>>1)-(a>>1));
        y4 = y3+a-2;

        x3 = x1+((pFont->ls>>1)-(a>>1));
        x4 = x3+a-2;
    }
    else
    {
        x3 = x1+1;
        y3 = y1+1;
        x4 = x1+pFont->ls-1;
        y4 = y1+pFont->lh-1;
    }

    gfxSetColor(fc);
    if (pItem->type == ELT_SELECTOR && pItem->selected)
    {
        //gfxSetColor(clr2std(kColorMagenta));
        //gfxFillBox(x3, y3, x4, y4);

        gfxSetColor(clr2std(kColorWhite));
        gfxLine(x3, y3, x4, y4);
        gfxLine(x4, y3, x3, y4);
    }
    else
    {
        if (pItem->enabled)
        {
            gfxSetColor(clr2std(kColorGrey27));
            gfxFillBox(x3, y3, x4, y4);
        }

        if (pItem->value)
        {
            if (pItem->enabled)
                gfxSetColor(clr2std(kColorGrey18));

            gfxLine(x3, y3, x4, y4);
            gfxLine(x4, y3, x3, y4);
        }
    }

    gfxSetColor(fc);
    gfxRect(x3, y3, x4, y4);
    printextShadow(x1+(pFont->ls<<1), y1, fc, pItem->readyLabel, pFont);
}

char DIALOG_HANDLER::GetItemCoords(DIALOG_ITEM* pItem, int* x1, int* y1, int* x2, int* y2)
{
    if (pItem->readyLabel)
    {
        *x1 = pHud->content.x1+(pItem->x * pFont->ls);
        *y1 = pHud->content.y1+(pItem->y * pFont->lh);
        *x2 = *x1 + (pItem->readyLabelLen * pFont->ls);
        *y2 = *y1 + pFont->lh;

        switch(pItem->type)
        {
            case CHECKBOX:
            case ELT_SELECTOR:
                *x2 = *x2 + pFont->ls;
                if (pItem->readyLabelLen)
                    *x2 = *x2 + pFont->ls;
                break;
        }

        return 1;
    }

    return 0;
}

void DIALOG_HANDLER::PrintText(DIALOG_ITEM* pItem, char fc, short bc)
{
    int x1, y1, x2, y2;
    if (bc < 0)
    {
        x1 = pHud->content.x1+(pItem->x*pFont->ls);
        y1 = pHud->content.y1+(pItem->y*pFont->lh);
    }
    else
    {
        if (!GetItemCoords(pItem, &x1, &y1, &x2, &y2))
            return;

        gfxSetColor((char)bc);
        gfxFillBox(x1, y1, x2, y2);
    }

    printextShadow(x1, y1, fc, pItem->readyLabel, pFont);
}

void DIALOG_HANDLER::SetLabel(DIALOG_ITEM* pItem, char *__format, ...)
{
    if (pItem->readyLabel == pItem->formatLabel
        || (!pItem->readyLabel && (pItem->readyLabel = (char*)malloc(128)) == NULL))
                return;

    va_list argptr;
    va_start(argptr, __format);
    pItem->readyLabelLen = vsprintf(pItem->readyLabel, __format, argptr);
    va_end(argptr);
}

void DIALOG_HANDLER::SetValue(int nGroup, int nValue)
{
    static DIALOG_ITEM* pItem = pDlg;
    
    while(pItem->tabGroup != nGroup)
    {
        pItem++;
        if (pItem->type == CONTROL_END)
            pItem = pDlg;
    }
    
    pItem->value = nValue;
}

int DIALOG_HANDLER::GetValue(int nGroup)
{
    static DIALOG_ITEM* pItem = pDlg;
    
    while(pItem->tabGroup != nGroup)
    {
        pItem++;
        if (pItem->type == CONTROL_END)
            pItem = pDlg;
    }
    
    return pItem->value;
}

DIALOG_ITEM* FindItem(DIALOG_ITEM* dialog, int nID)
{
    for (DIALOG_ITEM* p = dialog; p->type != CONTROL_END; p++)
    {
        if (p->tabGroup == nID)
            return p;
    }
    
    return NULL;
}

void ShowSectorData(int nSector, BOOL xFirst, BOOL showDialog)
{
    dassert(nSector >= 0 && nSector < kMaxSectors);
    sectortype* pSect =& sector[nSector];
    char buf[256], *pBuf = buf;
    int i;

    pBuf += sprintf(pBuf, "Sector #%d: Height=%dp, Area=%d", nSector, klabs(pSect->floorz-pSect->ceilingz)>>8, AreaOfSector(pSect));
    if (pSect->alignto)
        pBuf += sprintf(pBuf, ", Align wall=#%d", pSect->wallptr + pSect->alignto);
    
    i = sectCountParts(nSector);
    pBuf += sprintf(pBuf, ", Parts=%d", i);
    
    if (pSect->extra > 0 && xFirst)
    {
        if (showDialog)
        {
            if (testXSectorForLighting(pSect->extra))
            {
                DIALOG_HANDLER dialog(&gMapedHud, dlgXSectorFX);
                dlgXSectorFXToDialog(&dialog, nSector);
                dialog.Paint();
            }
            else
            {
                DIALOG_HANDLER dialog(&gMapedHud, dlgXSector);
                dlgXSectorToDialog(&dialog, nSector);
                dialog.Paint();
            }
        }

        pBuf += sprintf(pBuf, ", Extra=%d, XRef=%d", pSect->extra, xsector[pSect->extra].reference);
    }
    else if (showDialog)
    {
        DIALOG_HANDLER dialog(&gMapedHud, dlgSector);
        dlgSectorToDialog(&dialog, nSector);
        dialog.Paint();
    }

    if (searchstat == OBJ_FLOOR)
        gMapedHud.SetTile(pSect->floorpicnum, pSect->floorpal, pSect->floorshade);
    else
        gMapedHud.SetTile(pSect->ceilingpicnum, pSect->ceilingpal, pSect->ceilingshade);

    gMapedHud.SetMsg(buf);
}

void ShowWallData(int nWall, BOOL xFirst, BOOL showDialog)
{
    dassert(nWall >= 0 && nWall < kMaxWalls);
    walltype* pWall =& wall[nWall];
    int nSect = sectorofwall(nWall);
    char buf[256], *pBuf = buf;
    double nLen, t;
    int nAng, i;

    int x1, y1, x2, y2;
    getWallCoords(nWall, &x1, &y1, &x2, &y2);

    if (showDialog)
    {
        if (pWall->extra > 0 && xFirst)
        {
            DIALOG_HANDLER dialog(&gMapedHud, dlgXWall);
            dlgXWallToDialog(&dialog, nWall);
            dialog.Paint();
        }
        else
        {
            DIALOG_HANDLER dialog(&gMapedHud, dlgWall);
            dlgWallToDialog(&dialog, nWall);
            dialog.Paint();
        }
    }

    if (pWall->cstat & kWallOneWay)         pBuf += sprintf(pBuf, "One way wall");
    else if (pWall->cstat & kWallMasked)    pBuf += sprintf(pBuf, "Masked wall");
    else if (pWall->nextwall < 0)           pBuf += sprintf(pBuf, "Solid wall");
    else                                    pBuf += sprintf(pBuf, "Wall");

    nLen = exactDist(x2 - x1, y2 - y1);
    pBuf += sprintf(pBuf, " #%d: Length=%d", nWall, (int)nLen);
    if (grid)
    {
        double nGrid = (double)(nLen / (2048>>grid));
        if (modf(nGrid, &t))
        {
            pBuf += sprintf(pBuf, " (%2.1fG)", nGrid);
        }
        else
        {
            pBuf += sprintf(pBuf, " (%dG)", (int)nGrid);
        }
    }

    pBuf += sprintf(pBuf, ", Angle=%d", getangle(x2 - x1, y2 - y1) & kAngMask);

    if (pWall->extra > 0)
        pBuf += sprintf(pBuf, ", Extra=%d, XRef=%d", pWall->extra, xwall[pWall->extra].reference);

    sectortype* pSect = &sector[nSect];
    if (pSect->wallptr == nWall) pBuf += sprintf(pBuf, " [FIRST]");
    if (pSect->alignto && nWall - pSect->wallptr == pSect->alignto)
        pBuf += sprintf(pBuf, " [AUTO-ALIGN]");


    gMapedHud.SetTile((searchstat == OBJ_MASKED) ? pWall->overpicnum : pWall->picnum, pWall->pal, pWall->shade);
    gMapedHud.SetMsg(buf);
}

void ShowMapInfo(BOOL showDialog)
{
    gMapedHud.SetMsg(gMapInfoStr);
    if (!showDialog)
        return;

    char buf[64], *pBuf;
    int x1, y1, x2, y2, x3, y3, x4, y4, x, y;
    int nLongest = 0, i = LENGTH(gMapStatsNames), t;
    int nStat, nSkill, nPerc, nMode = gPreview.mode;
    int nCurVal, nTotVal;

    const char kColorNormalText     = clr2std(kColorLightCyan);
    const char kColorHeaderText     = clr2std(kColorWhite);
    const char kColorHeaderBack     = clr2std(kColorGreen);
    const char kColorProgRectLine   = clr2std(kColorCyan);
    const char kColorProgPercText   = clr2std(19);
    const char kColorProgTextZero   = clr2std(20);
    const char kColorProgPercFull   = clr2std(kColorBlue);
    const char kColorProgPerc       = clr2std(kColorMagenta);


    gMapedHud.content.GetCoords(&x1, &y1, &x2, &y2);
    ROMFONT* pFont = gMapedHud.GetFont(kHudFontCont);
    int fw = pFont->ls, fh = pFont->lh;
    int nProgWidth = fw * 6;
    int nStep = fw * 13;

    while(--i >= 0) // get longest string
    {
        if ((t = strlen(gMapStatsNames[i])) > nLongest)
            nLongest = t;
    }

    t = sprintf(buf, "TOTAL SPRITES:")*fw;

    gfxSetColor(kColorHeaderBack);
    gfxFillBox(x1, y1, x1+t, y1+fh);
    printextShadow(x1, y1, kColorHeaderText, buf, pFont);

    y = y1+fh;
    for (i = 0; i < kMapStatMax; i++)
    {
        pBuf = buf;
        pBuf += sprintf(pBuf, "%s", gMapStatsNames[i]);
        t = nLongest-strlen(gMapStatsNames[i]);
        while(--t >= 0)
            *pBuf = '.', pBuf++;

        sprintf(pBuf, ".:%03d", ClipHigh(MapStats::Get(nMode, i), 999));
        printextShadow(x1, y, kColorNormalText, buf, pFont);
        y+=fh;
    }

    x = x1+(fw<<4), y = y1 + fh;
    for (nSkill = 0; nSkill < 5; nSkill++, x+=nStep, y = y1 + fh)
    {
        pBuf = buf;
        if (gPreview.difficulty >= 5 || nSkill == gPreview.difficulty)
            *pBuf = '*', pBuf++; // mark current difficulty

        sprintf(pBuf, "SKILL #%d", nSkill + 1);

        t = strlen(buf)*fw;
        gfxSetColor(kColorHeaderBack);
        gfxFillBox(x, y1, x + t, y1 + fh);
        printextShadow(x, y1, kColorHeaderText, buf, pFont);

        for (nStat = 0; nStat < kMapStatMax; nStat++)
        {
            x3 = x;     x4 = x3 + nProgWidth;
            y3 = y;     y4 = y3 + fh;

            gfxSetColor(kColorProgRectLine);
            gfxRect(x3, y3, x4, y4);

            nTotVal = MapStats::Get(nMode, nStat);
            nCurVal = MapStats::Get(nMode, nSkill, nStat);
            if ((nPerc = (100 * nCurVal)/ClipLow(nTotVal, 1)) > 0)
            {
                gfxSetColor((nPerc >= 100) ? kColorProgPercFull : kColorProgPerc);
                t = x3 + perc2val(nPerc, nProgWidth) - 1;
                while(t > x3)
                    gfxVLine(t, y3+1, y4-1), t-=3;

                t = sprintf(buf, "%d%%", nPerc)*fw;
                printextShadow(x3 + ((nProgWidth>>1) - (t>>1)), y, kColorProgPercText, buf, pFont);
            }
            else
            {
                gfxSetColor(clr2std(30));

                t = x4 - 1;
                while(t > x3)
                    gfxVLine(t, y3+1, y4-1), t-=3;

                t = sprintf(buf, "---")*fw;
                printextShadow(x3 + ((nProgWidth>>1) - (t>>1)), y, kColorProgTextZero, buf, pFont);
            }

            t = sprintf(buf, "%03d", ClipHigh(nCurVal, 999));
            printextShadow(x4+4, y, kColorNormalText, buf, pFont);
            y+=fh;
        }
    }

    i = LENGTH(gGameNames);
    while(--i >= 0)
    {
        if (gGameNames[i].id == nMode)
        {
            t = sprintf(buf, "Showing statistics for game mode: %s", gGameNames[i].name)*fw;
            printextShadow(x1+((x2-x1>>1)) - (t>>1), y2-(fh>>1)+1, kColorNormalText, buf, pFont);
            break;
        }
    }
}

void ShowSpriteData(int nSprite, BOOL xFirst, BOOL showDialog)
{
    dassert(nSprite >= 0 && nSprite < kMaxSprites);
    spritetype* pSpr =& sprite[nSprite];
    char buf[256], *pBuf = buf;
    int nComment;

    if (isMarkerSprite(nSprite))
    {
        pBuf += sprintf(pBuf, "Marker #%d: ", nSprite);
        if (pSpr->ang)
        {
            pBuf += sprintf(pBuf, "rotate %s", (pSpr->ang < 0) ? "counter clockwise" : "clockwise");
            double nTimes = (double)(klabs(pSpr->ang))/kAng360;
            if (nTimes >= 1)
                pBuf += sprintf(pBuf, " around %2.1f times", nTimes);
        }
        else
        {
            pBuf += sprintf(pBuf, "no rotation");
        }
    }
    else
    {
        pBuf += sprintf(pBuf, "Sprite #%d: Statnum=%d", nSprite, pSpr->statnum);
    }

    if (pSpr->extra > 0 && xFirst)
    {
        if (showDialog)
        {
            DIALOG_HANDLER dialog(&gMapedHud, dlgXSprite);
            dlgXSpriteToDialog(&dialog, nSprite);
            dialog.Paint();
        }

        pBuf += sprintf(pBuf, ", Extra=%d, XRef=%d", pSpr->extra, xsprite[pSpr->extra].reference);
    }
    else if (showDialog)
    {
        DIALOG_HANDLER dialog(&gMapedHud, dlgSprite);
        dlgSpriteToDialog(&dialog, nSprite);
        dialog.Paint();
    }

    gMapedHud.SetTile(pSpr->picnum, pSpr->pal, pSpr->shade);
    gMapedHud.SetMsg(buf);
}

char sectXPropertiesSet(int nSect, int nVal)
{
    GetXSector(nSect);
    DIALOG_HANDLER dialog(&gMapedHud, dlgXSector);
    dlgDialogToXSector(&dialog, nSect, nVal);
    return 1;
}

char EditSectorData(int nSector, BOOL xFirst)
{
    char r;
    
    ShowSectorData(nSector, xFirst);
    if (xFirst)
    {
        GetXSector(nSector);

        DIALOG_HANDLER dialog(&gMapedHud, dlgXSector);
        dlgXSectorToDialog(&dialog, nSector);
        if ((r = dialog.Edit()) > 0)
            ProcessSectors(sectXPropertiesSet, -1, 0, BMODE);
    }
    else
    {
        DIALOG_HANDLER dialog(&gMapedHud, dlgSector);
        dlgSectorToDialog(&dialog, nSector);
        if ((r = dialog.Edit()) > 0)
            dlgDialogToSector(&dialog, nSector);
    }

    CleanUp();
    vel = svel = angvel = 0;
    ShowSectorData(nSector, TRUE);
    return r;
}

char sectFXPropertiesSet(int nSect, int nVal)
{
    GetXSector(nSect);
    DIALOG_HANDLER dialog(&gMapedHud, dlgXSectorFX);
    dlgDialogToXSectorFX(&dialog, nSect, nVal);
    return 1;
}

char EditSectorFX(int nSector)
{
    int bShowHglt = gScreen2D.prefs.showHighlight; gScreen2D.prefs.showHighlight = 0;
    int bUndoCam = gMisc.undoCamRestore; gMisc.undoCamRestore = 0;
    int bShowMap = gScreen2D.prefs.showMap;
    int bPan = gMisc.pan; gMisc.pan = 1;
    char r;
    
    if (gScreen2D.prefs.showMap == 0)
        gScreen2D.prefs.showMap = 1;
    
    last2DMapState = gScreen2D.prefs.showMap;
    
    mapState.Make(0); // restore after editing
    sectFXPreviewInit();
    mapState.Make(0); // restore while editing

    ShowSectorData(nSector, TRUE);
    GetXSector(nSector);

    DIALOG_HANDLER dialog(&gMapedHud, dlgXSectorFX);
    dlgXSectorFXToDialog(&dialog, nSector);
    gNoTransluc = 1; // for dialog edit loop
    
    if ((r = dialog.Edit()) > 0)
    {
        mapState.Load(0);
        ProcessSectors(sectFXPropertiesSet, -1, 0, BMODE);
    }
    else
        mapState.Load(0);
    
    mapState.Remove();
    
    gScreen2D.prefs.showHighlight = bShowHglt;
    gScreen2D.prefs.showMap = bShowMap;
    gMisc.undoCamRestore = bUndoCam;
    gMisc.pan = bPan;
    
    CleanUp();
    vel = svel = angvel = 0;
    ShowSectorData(nSector, TRUE);
    return r;
}

char wallXPropertiesSet(int nWall, int)
{
    GetXWall(nWall);
    DIALOG_HANDLER dialog(&gMapedHud, dlgXWall);
    dlgDialogToXWall(&dialog, nWall);
    return 1;
}

char EditWallData(int nWall, BOOL xFirst)
{
    int bUndoCam = gMisc.undoCamRestore; gMisc.undoCamRestore = 0;
    int bPan = gMisc.pan; gMisc.pan = 1;
    char r;
    
    ShowWallData(nWall, xFirst);
    if (xFirst)
    {
        mapState.Make(0); // restore after editing

        GetXWall(nWall);

        DIALOG_HANDLER dialog(&gMapedHud, dlgXWall);
        dlgXWallToDialog(&dialog, nWall);
        if ((r = dialog.Edit()) > 0)
        {
            mapState.Load(0);
            ProcessWalls(wallXPropertiesSet, 0, false, BMODE);
        }
        else
            mapState.Load(0);

        mapState.Remove();
    }
    else
    {
        DIALOG_HANDLER dialog(&gMapedHud, dlgWall);
        dlgWallToDialog(&dialog, nWall);
        if ((r = dialog.Edit()) > 0)
            dlgDialogToWall(&dialog, nWall);
    }

    gMisc.undoCamRestore = bUndoCam;
    gMisc.pan = bPan;
        
    CleanUp();
    vel = svel = angvel = 0;
    ShowWallData(nWall, TRUE);
    return r;
}

char sprXPropertiesSet(spritetype* pSpr, int)
{
    GetXSprite(pSpr->index);
    DIALOG_HANDLER dialog(&gMapedHud, dlgXSprite);
    dlgDialogToXSprite(&dialog, pSpr->index);
    return 1;
}

char EditSpriteData(int nSprite, BOOL xFirst)
{
    char r;
    
    ShowSpriteData(nSprite, xFirst);
    if (xFirst)
    {
        GetXSprite(nSprite);

        DIALOG_HANDLER dialog(&gMapedHud, dlgXSprite);
        dlgXSpriteToDialog(&dialog, nSprite);
        if ((r = dialog.Edit()) > 0)
            ProcessSprites(sprXPropertiesSet, 0, BMODE);
    }
    else
    {
        DIALOG_HANDLER dialog(&gMapedHud, dlgSprite);
        dlgSpriteToDialog(&dialog, nSprite);
        if ((r = dialog.Edit()) > 0)
            dlgDialogToSprite(&dialog, nSprite);
    }

    CleanUp();
    AutoAdjustSprites();
    vel = svel = angvel = 0;
    ShowSpriteData(nSprite, xFirst);
    return r;
}

char helperSetPanAngle(DIALOG_ITEM* dialog, DIALOG_ITEM *control, BYTE key)
{
    if ((key == KEY_F10 || key == KEY_SPACE)
        && searchsector >= 0)
        {
            control->value = (GetWallAngle(sector[searchsector].wallptr) + kAng90) & kAngMask;
            return 0;
        }

    return key;
}

char helperGetNextUnusedID(DIALOG_ITEM* dialog, DIALOG_ITEM *control, BYTE key)
{
    int i;
    if (key == KEY_F10)
    {
        if ((i = findUnusedChannel(dialog)) == -1) return key;
        control->value = i;
        return 0;
    }

    return key;
}

char helperDoSectorFXDialog(DIALOG_ITEM*, DIALOG_ITEM*, BYTE key)
{
    if (key == KEY_SPACE || key == KEY_ENTER)
    {
        if (!EditSectorFX(searchsector))
            return 0; // back one level
    }
    
    // break editing
    return key;
}

char helperAuditSound(DIALOG_ITEM* dialog, DIALOG_ITEM *control, BYTE key)
{
    int nType = 0;
    int i = 0;

    switch ( key )
    {
        case KEY_UP:
            for (i = control->value+1; i < 65535; i++)
            {
                if (gSoundRes.Lookup(i, "SFX") != NULL)
                {
                    control->value = i;
                    break;
                }
            }
            return 0;
        case KEY_DOWN:
            if (control->value == 1)
            {
                control->value = 0;
                return 0;
            }
            for (i = control->value-1; i > 0; i--)
            {
                if (gSoundRes.Lookup(i, "SFX") != NULL)
                {
                    control->value = i;
                    break;
                }
            }
            return 0;
        case KEY_F10:
        case KEY_SPACE:
            if (dialog == dlgXWall)
            {
                switch (dialog->value)
                {
                    case kWallGib:
                        if (control->tabGroup != kWallData) break;
                        i = helperPickGibType(control->value, OBJ_WALL);
                        if (i < 0)
                            return key;

                        control->value = i;
                        return 0;
                    case kWallStack:
                        if (control->tabGroup != kWallData) break;
                        else if ((i = findUnusedStack()) >= 0) control->value = i;
                        return 0;
                }
            }
            else if (dialog == dlgXSprite)
            {
                switch (nType = dialog->value)
                {
                    case kMarkerDudeSpawn:
                        if (!rngok(control->tabGroup, kSprDialogData1, kSprDialogData4)) break;
                        helperPickEnemyTile(dialog, control, key);
                        return 0;
                    case kDudeModernCustom:
                    case kModernCustomDudeSpawn:
                        if (!rngok(control->tabGroup, kSprDialogData1, kSprDialogData3)) break;
                        helperPickCustomDude(dialog, control, key);
                        return 0;
                    case kMarkerUpLink:
                    case kMarkerUpWater:
                    case kMarkerUpStack:
                    case kMarkerUpGoo:
                    case kMarkerLowLink:
                    case kMarkerLowWater:
                    case kMarkerLowStack:
                    case kMarkerLowGoo:
                        if (control->tabGroup != kSprDialogData1) break;
                        else if ((i = findUnusedStack()) >= 0) control->value = i;
                        return 0;
                    case kMarkerPath:
                        if (control->tabGroup < kSprDialogData1 || control->tabGroup > kSprDialogData2) break;
                        else if ((i = findUnusedPath(dlgXSprite, control)) < 0) return key;
                        control->value = i;
                        return 0;
                    case kModernRandomTX:
                    case kModernSequentialTX:
                        if (control->tabGroup < kSprDialogData1 || control->tabGroup > kSprDialogData4) break;
                        else if ((i = findUnusedChannel(dlgXSprite)) == -1) return key;
                        control->value = i;
                        return 0;
                    case kThingObjectGib:
                    case kThingObjectExplode:
                        if (control->tabGroup < kSprDialogData1 || control->tabGroup > kSprDialogData3) break;
                        i = helperPickGibType(control->value, OBJ_SPRITE);
                        if (i < 0)
                            return key;

                        control->value = i;
                        return 0;
                    case kGenSound:
                        for (DIALOG_ITEM *data4 = dialog; data4->type != CONTROL_END; data4++)
                        {
                            if (data4->tabGroup != kSprDialogData4) continue;
                            i = data4->value;
                            break;
                        }
                        break;
                }
            }


            auditSound(control->value, nType, 1);
            return 0;
    }

    return key;
}

NAMED_TYPE gSpriteNamesEx[] =
{
    { kDudeBurningInnocent,         "Burning Innocent"   },
    { kDudeBurningCultist,          "Burning Cultist"    },
    { kDudeBurningZombieAxe,        "Burning Axe Zombie" },
    { kDudeBurningZombieButcher,    "Burning Butcher"    },
    { kDudeBurningTinyCaleb,        "Burning Tiny Caleb" },
    { kDudeBurningBeast,            "Burning Beast"      },
};

int helperPickTypeHelper(int nGroup, int nID, char* title)
{
    SELITEM buf, *e; VOIDLIST list(sizeof(buf));
    AUTODATA* pData;
    
    for (int i = 0; i < autoDataLength; i++)
    {
        pData = &autoData[i];
        if ((pData->group & nGroup) == 0)
            continue;
        
        buf.id          = pData->type;
        buf.group       = pData->group;
        buf.picnum      = pData->picnum;
        buf.pal         = pData->plu;
        buf.shade       = 0;
        buf.data1       = i;
        
        if (isempty(gSpriteNames[pData->type]))
        {
            int j = LENGTH(gSpriteNamesEx);
            while(--j >= 0 && pData->type != gSpriteNamesEx[j].id);
            sprintf(buf.name, "%0.31s", (j >= 0) ? gSpriteNamesEx[j].name : "Unnamed");
            
        }
        else
            sprintf(buf.name, "%0.31s", gSpriteNames[pData->type]);
        
        list.AddUnique(&buf);
    }
    
    if ((e = selectItem((SELITEM*)list.First(), list.Length(), nID, title)) != NULL)
        return e->id;
    
    return -1;
}

char helperPickEnemyTile(DIALOG_ITEM* dialog, DIALOG_ITEM *control, BYTE key)
{
    int value;
    if (key == KEY_F10 || key == KEY_SPACE)
    {
        if ((value = helperPickTypeHelper(kOGrpDude|kOGrpDudeSpawn, control->value, "Select enemy to spawn")) >= 0)
            control->value = value;
    }

    return key;
}

char helperPickItemTile(DIALOG_ITEM* dialog, DIALOG_ITEM *control, BYTE key)
{
    int value;
    if (key == KEY_F10 || key == KEY_SPACE)
    {
        if ((value = helperPickTypeHelper(kOGrpWeapon | kOGrpAmmo | kOGrpAmmoMix | kOGrpItem | kOGrpItemUser, control->value, "Select item")) >= 0)
            control->value = value;
    }

    return key;
}

char helperPickIniMessage(DIALOG_ITEM* dialog, DIALOG_ITEM *control, BYTE key)
{
    if (key != KEY_F10 && key != KEY_SPACE)
        return key;
    
    char messageType; 
    char messages[kMaxMessages][kMaxMessageLength], tmpbuf[BMAX_PATH];
    NAMED_TYPE iniMessages[kMaxMessages]; DIALOG_ITEM* p;
    char *pName, *pKey, *pVal;
    IniFile* pEpisode = NULL;
    int nID, nPrevNode;
    int i, n;
    
    // Only for sprites: check if focused on Lock msg
    // to setup messages for locked
    // state.
    
    messageType = (dialog == dlgXSprite && control->tabGroup == 47);
    
    if (!messageType)
    {
        // Check if this supposed to be a normal message which
        // could be triggered by any
        // object types?
        
        for (p = dialog; p->tabGroup != CONTROL_END; p++)
        {
            if (p->tabGroup == 3 && p->value == 3 && control->tabGroup == 5)
            {
                // Has TX ID set to message
                // channel and focused on
                // cmd field!
                
                messageType = 2;
                break;
            }
        }
    }
    
    if (!messageType)
        return key;

    strcpy(tmpbuf, gPaths.episodeIni);
    while ((pName = browseOpenFS(tmpbuf, ".INI")) != NULL)
    {
        if (pEpisode)
            delete(pEpisode);

        pEpisode = new IniFile(pName);
        if (!pEpisode->SectionExists("Episode1"))
        {
            getFilename(pName, buffer);
            Alert("%s is not an episode INI.", buffer);
            continue;
        }

        getFilename(gPaths.maps, buffer);
        if (!pEpisode->SectionExists(buffer))
        {
            Alert("No map section %s found!", buffer);
            continue;
        }

        nPrevNode = -1, i = 0;
        while(pEpisode->GetNextString(&pKey, &pVal, &nPrevNode, buffer))
        {
            if (pVal && isIdKeyword(pKey, "Message", &nID))
            {
                n = strlen(pVal);
                sprintf(messages[i], "%0.60s", (n) ? pVal : "<empty>");
                if (n >= 60)
                    strcat(messages[i], "...");

                iniMessages[i].name = messages[i];
                iniMessages[i].id = nID;
                
                if (messageType == 2)
                    iniMessages[i].id += kCmdNumberic - 1;
                
                i++;
            }
        }

        if (i > 0)
        {
            if ((i = showButtons(iniMessages, i, "Pick message")) >= mrUser)
            {
                strcpy(gPaths.episodeIni, tmpbuf);
                if (gPreview.pEpisode)
                    delete(gPreview.pEpisode);

                gPreview.pEpisode = new IniFile(gPaths.episodeIni);
                control->value = i - mrUser;
                break;
            }
        }
        else
        {
            Alert("No messages found in %s.", tmpbuf);
        }
    }

    if (pEpisode)
        delete(pEpisode);

    return key;
}

static char helperFindNextSide(DIALOG_ITEM* dialog, DIALOG_ITEM *control, BYTE key)
{
    const int strsiz = 48;
    
    NAMED_TYPE *pPair; char* pStr;
    VOIDLIST names(sizeof(*pPair)), string(strsiz);
    int nWall, nSect, i, s, e;
    DIALOG_ITEM* p;

    if ((key == KEY_F10 || key == KEY_SPACE) && (p = FindItem(dialog, 3)) != NULL)
    {
        nWall = lastwall(p->value); // get wall index from point2
        nSect = sectorofwall(nWall);
        
        i = numsectors;
        while(--i >= 0)
        {
            if (i == nSect)
                continue;

            getSectorWalls(i, &s, &e);
            while(s <= e)
            {
                if (isNextWallOf(nWall, s))
                {
                    pStr = (char*)string.Add();
                    sprintf(pStr, "Sector #%d with wall #%d", i, s);
                    
                    pPair = (NAMED_TYPE*)names.Add();
                    pPair->id = s;
                }
                
                s++;
            }
        }
        
        if ((i = names.Length()) > 0)
        {
            pPair = (NAMED_TYPE*)names.First();
            
            if (i > 1)
            {
                for (pStr = (char*)string.First(); *pStr != '\0'; pStr+=strsiz, pPair++)
                    pPair->name = pStr; // update string pointers
                
                if ((i = showButtons((NAMED_TYPE*)names.First(), i, "Next sector / wall pair")) == mrCancel)
                    return key;
                
                i -= mrUser;
                for (pPair = (NAMED_TYPE*)names.First(); pPair->id != i; pPair++);
            }
            
            if ((p = FindItem(dialog, 6)) != NULL)
                p->value = wallGetSect(pPair->id); // auto set nextsector
            
            if ((p = FindItem(dialog, 5)) != NULL)
                p->value = pPair->id; // auto set nextwall
            
            return key;
        }
        
        BeepFail();
        Alert("Next side not found for wall %d!", nWall);
    }

    return key;
}

static char helperPickCustomDude(DIALOG_ITEM* dialog, DIALOG_ITEM *control, BYTE key)
{
    if (key == KEY_F10 || key == KEY_SPACE)
    {
        int i, value, data[3] = {0, 0, 0};
        SELITEM buf, *e; VOIDLIST list(sizeof(buf));
        DIALOG_ITEM* p;
        
        i = helperFillUserDudesList(&list);
        if (i > 0 && (e = selectItem((SELITEM*)list.First(), list.Length(), control->value)) != NULL)
        {
            if (helperGetDataForCustomDude(e, data))
            {
                if ((p = FindItem(dialog, kSprDialogData1)) != NULL) p->value = data[0];
                if ((p = FindItem(dialog, kSprDialogData2)) != NULL) p->value = data[1];
                if ((p = FindItem(dialog, kSprDialogData3)) != NULL) p->value = data[2];
            }
        }
    }

    return key;
}

static void sectFXPreviewInit(void)
{
    trBasePointInit();
    sndInit(); sfxInit();
    gPostCount = 0;
    
    for (int i = 0; i < numsectors; i++)
    {
        for (int j = headspritesect[i]; j >= 0; j = nextspritesect[j])
        {
            spritetype* pSpr = &sprite[j];
            
            if (IsDudeSprite(pSpr))
            {
                int zt, zb;
                GetSpriteExtents(pSpr, &zt, &zb);
                if (zb >= getflorzofslope(pSpr->sectnum, pSpr->x, pSpr->y))
                    pSpr->flags |= (kPhysGravity|kPhysMove|kPhysFalling);
            }
            else if (IsThingSprite(pSpr))
            {
                int nType = pSpr->type - kThingBase;
                pSpr->flags = thingInfo[nType].flags;
                if (pSpr->flags & kPhysGravity)
                    pSpr->flags |= kPhysFalling;
            }
        }
    }
}

char sectFXThetaSet(int nSect, int nVal)
{
    if (sector[nSect].extra > 0)
        xsector[sector[nSect].extra].bobTheta = nVal;
    
    return 1;
}

static char helperPreviewFX(DIALOG_ITEM* dialog, DIALOG_ITEM *control, BYTE key)
{
    static int time = 0;
    
    char c = clr2std(BLINKTIME(32) ? kColorWhite : kColorLightGray);
    char isWall = (dialog == dlgXWall);
    char in3D = (ED23 || ED3D);
    char in2D = (ED23 || ED2D);
    
    if (in2D)
    {
        if (isWall && !in3D)
            return key;
        
        switch(control->tabGroup)
        {
            case 5:  case 11:
            case 14: case 25:
                gScreen2D.prefs.showMap = 1;
                break;
            case 6:  case 10:
            case 15: case 26:
                gScreen2D.prefs.showMap = 2;
                break;
            default:
                gScreen2D.prefs.showMap = last2DMapState;
                break;
        }
    }
    
    if (in3D && keystatus[KEY_Q])
        processMouseLook3D(), key = 0;
    
    // for dialog edit loop
    gNoTransluc = gForceRedraw = 1;
    
    switch(key)
    {
        case 0:
        case KEY_RIGHT:     case KEY_LEFT:
        case KEY_LCTRL:     case KEY_RCTRL:
        case KEY_LALT:      case KEY_RALT:
        case KEY_LSHIFT:    case KEY_RSHIFT:
            break;
        case KEY_F11:
            if (in2D)
            {
                gScreen2D.prefs.showMap = (gScreen2D.prefs.showMap == 1) ? 2 : 1;
                last2DMapState = gScreen2D.prefs.showMap;
                mapState.Load(1);
            }
            break;
        default:
            if (isWall)
            {
                if (irngok(control->tabGroup, 7, 9))
                   mapState.Load(0);
            }
            else
            {
                if (control->tabGroup == 13 || control->tabGroup == 19)
                {
                    key = helperSetPanAngle(dialog, control, key);
                    break;
                }
                
                if (control->tabGroup == 22)
                    ProcessSectors(sectFXThetaSet, -1, control->value, BMODE);
                
                if (irngok(control->tabGroup, 12, 27))
                    mapState.Load(1);
            }
            break;
    }

    if (totalclock >= time + 4)
    {
        if (isWall)
        {
            ProcessWalls(wallXPropertiesSet, 0, false, BMODE);
            InitSectorFX();
        }
        else
        {
            UndoSectorLighting();
            ProcessSectors(sectFXPropertiesSet, -1, 0x01, BMODE);
            InitSectorFX();
            
            trProcessBusy();
            actProcessSprites();
            actPostProcess();
        }
        
        if (in2D)
        {
            gScreen2D.ScreenClear();
            gScreen2D.ScreenDraw();
            
            if (!in3D)
            {
                DoSectorLighting();
                DoSectorPanning();
            }
        }
        
        if (in3D)
        {
            BackupHover();
            processDrawRooms();
            RestoreHover();
        }
        
        time = totalclock;
    }
    
    Rect r(windowx1, windowy1, windowx2, windowy2); r.scale(-4, -4);
    gfxDrawTextRect(&r, ALG_TOP|ALG_RIGHT, c, "FX PREVIEW", pFont);
    gMapedHud.DrawLogo();
   
    return key;
}

void dlgFlagsToDialog(DIALOG_HANDLER* pHandle, int nVal)
{
    pHandle->SetValue(1,    (nVal & 0x0001) != 0);
    pHandle->SetValue(2,    (nVal & 0x0002) != 0);
    pHandle->SetValue(3,    (nVal & 0x0004) != 0);
    pHandle->SetValue(4,    (nVal & 0x0008) != 0);
    pHandle->SetValue(5,    (nVal & 0x0010) != 0);
    pHandle->SetValue(6,    (nVal & 0x0020) != 0);
    pHandle->SetValue(7,    (nVal & 0x0040) != 0);
    pHandle->SetValue(8,    (nVal & 0x0080) != 0);
    pHandle->SetValue(9,    (nVal & 0x0100) != 0);
    pHandle->SetValue(10,   (nVal & 0x0200) != 0);
    pHandle->SetValue(11,   (nVal & 0x0400) != 0);
    pHandle->SetValue(12,   (nVal & 0x0800) != 0);
    pHandle->SetValue(13,   (nVal & 0x1000) != 0);
    pHandle->SetValue(14,   (nVal & 0x2000) != 0);
    pHandle->SetValue(15,   (nVal & 0x4000) != 0);
    pHandle->SetValue(16,   (nVal & 0x8000) != 0);
}

int dlgDialogToFlags(DIALOG_HANDLER* pHandle)
{
    int nFlags = 0x0000;

    if (pHandle->GetValue(1))       nFlags |= 0x0001;
    if (pHandle->GetValue(2))       nFlags |= 0x0002;
    if (pHandle->GetValue(3))       nFlags |= 0x0004;
    if (pHandle->GetValue(4))       nFlags |= 0x0008;
    if (pHandle->GetValue(5))       nFlags |= 0x0010;
    if (pHandle->GetValue(6))       nFlags |= 0x0020;
    if (pHandle->GetValue(7))       nFlags |= 0x0040;
    if (pHandle->GetValue(8))       nFlags |= 0x0080;
    if (pHandle->GetValue(9))       nFlags |= 0x0100;
    if (pHandle->GetValue(10))      nFlags |= 0x0200;
    if (pHandle->GetValue(11))      nFlags |= 0x0400;
    if (pHandle->GetValue(12))      nFlags |= 0x0800;
    if (pHandle->GetValue(13))      nFlags |= 0x1000;
    if (pHandle->GetValue(14))      nFlags |= 0x2000;
    if (pHandle->GetValue(15))      nFlags |= 0x4000;
    if (pHandle->GetValue(16))      nFlags |= 0x8000;
    return nFlags;
}

char helperSetFlags(DIALOG_ITEM* pItem, DIALOG_ITEM *control, BYTE key)
{
    if (key == KEY_F10 || key == KEY_SPACE)
    {
        DIALOG_HANDLER dialog(&gMapedHud, dlgFlagsPicker);
        dlgFlagsToDialog(&dialog, (short)control->value);

        if (dialog.Edit())
            control->value = (short)dlgDialogToFlags(&dialog);

        return 0;
    }

    return key;
}

static char helperXSectorSetData(DIALOG_ITEM* dialog, DIALOG_ITEM *control, BYTE key)
{
    DIALOG_ITEM *p;
    int nType = -1;
    int i;
    
    if (key == KEY_F10 || key == KEY_SPACE)
    {
        for (p = dialog; p->tabGroup != CONTROL_END; p++)
        {
            if (p->tabGroup == kSectType)
            {
                nType = p->value;
                break;
            }
        }
        
        switch(nType)
        {
            case kSectorPath:
            case kModernSectorPathSprite:
                if ((i = findUnusedPath(dialog, control)) < 0) break;
                control->value = i;
                return 0;
        }
    }
    
    return key;
}

void dlgXWallToDialog(DIALOG_HANDLER* pHandle, int nWall, char flags)
{
    int nXWall = wall[nWall].extra;
    dassert(nXWall > 0 && nXWall < kMaxXWalls);
    XWALL *pXWall = &xwall[nXWall];

    pHandle->SetValue(kWallType,        wall[nWall].type);
    pHandle->SetValue(kWallRX,          pXWall->rxID);
    pHandle->SetValue(kWallTX,          pXWall->txID);
    pHandle->SetValue(kWallState,       pXWall->state);
    pHandle->SetValue(kWallCmd,         pXWall->command);

    pHandle->SetValue(kWallGoingOn,     pXWall->triggerOn);
    pHandle->SetValue(kWallGoingOff,    pXWall->triggerOff);
    pHandle->SetValue(kWallBusyTime,    pXWall->busyTime);
    pHandle->SetValue(kWallWaitTime,    pXWall->waitTime);
    pHandle->SetValue(kWallRestState,   pXWall->restState);

    pHandle->SetValue(kWallTrPush,      pXWall->triggerPush);
    pHandle->SetValue(kWallTrVector,    pXWall->triggerVector);
    pHandle->SetValue(kWallTrTouch,     pXWall->triggerTouch);

    pHandle->SetValue(kWallKey,         pXWall->key);
    pHandle->SetValue(kWallPanX,        pXWall->panXVel);
    pHandle->SetValue(kWallPanY,        pXWall->panYVel);
    pHandle->SetValue(kWallPanAlways,   pXWall->panAlways);

    pHandle->SetValue(kWallDecoupled,   pXWall->decoupled);
    pHandle->SetValue(kWallOnce,        pXWall->triggerOnce);
    pHandle->SetValue(kWallLocked,      pXWall->locked);
    pHandle->SetValue(kWallInterrupt,   pXWall->interruptable);
    pHandle->SetValue(kWallLockout,     pXWall->dudeLockout);

    pHandle->SetValue(kWallData,        pXWall->data);

}

void dlgDialogToXWall(DIALOG_HANDLER* pHandle, int nWall, char flags)
{
    int nXWall = wall[nWall].extra;
    dassert(nXWall > 0 && nXWall < kMaxXWalls);
    XWALL *pXWall = &xwall[nXWall];

    wall[nWall].type            = pHandle->GetValue(kWallType);
    pXWall->rxID                = pHandle->GetValue(kWallRX);
    pXWall->txID                = pHandle->GetValue(kWallTX);

    pXWall->state               = pHandle->GetValue(kWallState);
    pXWall->busy                = pXWall->state << 16;
    pXWall->command             = pHandle->GetValue(kWallCmd);

    pXWall->triggerOn           = pHandle->GetValue(kWallGoingOn);
    pXWall->triggerOff          = pHandle->GetValue(kWallGoingOff);
    pXWall->busyTime            = pHandle->GetValue(kWallBusyTime);
    pXWall->waitTime            = pHandle->GetValue(kWallWaitTime);
    pXWall->restState           = pHandle->GetValue(kWallRestState);

    pXWall->triggerPush         = pHandle->GetValue(kWallTrPush);
    pXWall->triggerVector       = pHandle->GetValue(kWallTrVector);
    pXWall->triggerTouch        = pHandle->GetValue(kWallTrTouch);

    pXWall->key                 = pHandle->GetValue(kWallKey);
    pXWall->panXVel             = pHandle->GetValue(kWallPanX);
    pXWall->panYVel             = pHandle->GetValue(kWallPanY);
    pXWall->panAlways           = pHandle->GetValue(kWallPanAlways);

    pXWall->decoupled           = pHandle->GetValue(kWallDecoupled);
    pXWall->triggerOnce         = pHandle->GetValue(kWallOnce);
    pXWall->locked              = pHandle->GetValue(kWallLocked);
    pXWall->interruptable       = pHandle->GetValue(kWallInterrupt);
    pXWall->dudeLockout         = pHandle->GetValue(kWallLockout);

    pXWall->data                = pHandle->GetValue(kWallData);
}

void dlgWallToDialog(DIALOG_HANDLER* pHandle, int nWall, char flags)
{
    dassert(nWall >= 0 && nWall < kMaxWalls);
    walltype* pWall = &wall[nWall]; sectortype* pSect = NULL;
    int nSect = sectorofwall(nWall);
    int x, y, cz, fz;

    if (nSect >= 0)
        pSect = &sector[nSect];

    pHandle->SetValue(1, pWall->x);
    pHandle->SetValue(2, pWall->y);
    pHandle->SetValue(3, pWall->point2);
    pHandle->SetValue(4, sectorofwall(nWall));
    pHandle->SetValue(5, pWall->nextwall);
    pHandle->SetValue(6, pWall->nextsector);
    pHandle->SetValue(7, pWall->hitag);
    pHandle->SetValue(8, pWall->lotag);
    pHandle->SetValue(9, pWall->extra);

    pHandle->SetValue(10, pWall->picnum);
    pHandle->SetValue(11, pWall->overpicnum);
    pHandle->SetValue(12, pWall->shade);
    pHandle->SetValue(13, pWall->pal);
    pHandle->SetValue(14, pWall->xrepeat);
    pHandle->SetValue(15, pWall->yrepeat);
    pHandle->SetValue(16, pWall->xpanning);
    pHandle->SetValue(17, pWall->ypanning);

    pHandle->SetValue(18, pWall->cstat);

    pHandle->SetValue(19, GetWallAngle(nWall) & kAngMask);
    pHandle->SetValue(20, getWallLength(nWall));

    if (pSect)
    {
        getWallCoords(nWall, &x, &y);
        getzsofslope(nSect, x, y, &cz, &fz);
        pHandle->SetValue(21, klabs(cz - fz)>>8);
    }
    else
    {
        pHandle->SetValue(21, -1);
    }

}

void dlgDialogToWall(DIALOG_HANDLER* pHandle, int nWall, char flags)
{
    dassert(nWall >= 0 && nWall < kMaxWalls);
    walltype* pWall = &wall[nWall];

    pWall->x            = pHandle->GetValue(1);
    pWall->y            = pHandle->GetValue(2);
    pWall->point2       = pHandle->GetValue(3);
    // 4
    pWall->nextwall     = ClipRange(pHandle->GetValue(5), -1, numwalls);
    pWall->nextsector   = ClipRange(pHandle->GetValue(6), -1, numsectors);
    pWall->hitag        = pHandle->GetValue(7);
    pWall->type         = pHandle->GetValue(8);
    pWall->extra        = pHandle->GetValue(9);

    pWall->picnum       = pHandle->GetValue(10);
    pWall->overpicnum   = pHandle->GetValue(11);
    pWall->shade        = pHandle->GetValue(12);
    pWall->pal          = pHandle->GetValue(13);
    pWall->xrepeat      = pHandle->GetValue(14);
    pWall->yrepeat      = pHandle->GetValue(15);
    pWall->xpanning     = pHandle->GetValue(16);
    pWall->ypanning     = pHandle->GetValue(17);

    pWall->cstat        = pHandle->GetValue(18);
}

void dlgSectorToDialog(DIALOG_HANDLER* pHandle, int nSector, char flags)
{
    dassert(nSector >= 0 && nSector < kMaxSectors);
    sectortype* pSect =& sector[nSector];
    int i, cnt = 0;

    pHandle->SetValue(1, pSect->wallnum);
    pHandle->SetValue(2, pSect->wallptr);
    for (i = headspritesect[nSector]; i >= 0; i = nextspritesect[i])
    {
        if (sprite[i].statnum >= kMaxStatus) continue;
        cnt++;
    }

    pHandle->SetValue(3, cnt);
    pHandle->SetValue(4, headspritesect[nSector]);
    pHandle->SetValue(5, pSect->hitag);
    pHandle->SetValue(6, pSect->lotag);
    pHandle->SetValue(7, pSect->visibility);
    pHandle->SetValue(8, pSect->extra);

    pHandle->SetValue(9, pSect->ceilingpicnum);
    pHandle->SetValue(10, pSect->ceilingshade);
    pHandle->SetValue(11, pSect->ceilingpal);
    pHandle->SetValue(12, pSect->ceilingxpanning);
    pHandle->SetValue(13, pSect->ceilingypanning);
    pHandle->SetValue(14, pSect->ceilingheinum);
    pHandle->SetValue(15, pSect->ceilingz);
    pHandle->SetValue(16, pSect->ceilingstat);

    pHandle->SetValue(17, pSect->floorpicnum);
    pHandle->SetValue(18, pSect->floorshade);
    pHandle->SetValue(19, pSect->floorpal);
    pHandle->SetValue(20, pSect->floorxpanning);
    pHandle->SetValue(21, pSect->floorypanning);
    pHandle->SetValue(22, pSect->floorheinum);
    pHandle->SetValue(23, pSect->floorz);
    pHandle->SetValue(24, pSect->floorstat);
}

void dlgDialogToSector(DIALOG_HANDLER* pHandle, int nSector, char flags)
{
    dassert(nSector >= 0 && nSector < kMaxSectors);

    int i, s, e;
    getSectorWalls(nSector, &s, &e);
    sectortype* pSect =& sector[nSector];

    // 1
    i = pHandle->GetValue(2);
    if (s != i && irngok(i, s, e))
        setFirstWall(nSector, i);
    // 3
    // 4
    pSect->hitag                    = pHandle->GetValue(5);
    pSect->lotag                    = pHandle->GetValue(6);
    pSect->visibility               = pHandle->GetValue(7);

    pSect->ceilingpicnum            = pHandle->GetValue(9);
    pSect->ceilingshade             = pHandle->GetValue(10);
    pSect->ceilingpal               = pHandle->GetValue(11);
    pSect->ceilingxpanning          = pHandle->GetValue(12);
    pSect->ceilingypanning          = pHandle->GetValue(13);

    // forward set
    pSect->ceilingstat              = pHandle->GetValue(16);
    ceilSlopeSet(nSector,           pHandle->GetValue(14));
    ceilZSet(nSector,               pHandle->GetValue(15));


    pSect->floorpicnum              = pHandle->GetValue(17);
    pSect->floorshade               = pHandle->GetValue(18);
    pSect->floorpal                 = pHandle->GetValue(19);
    pSect->floorxpanning            = pHandle->GetValue(20);
    pSect->floorypanning            = pHandle->GetValue(21);

    // forward set
    pSect->floorstat                = pHandle->GetValue(24);
    floorSlopeSet(nSector,          pHandle->GetValue(22));
    floorZSet(nSector,              pHandle->GetValue(23));
}


void dlgSpriteToDialog(DIALOG_HANDLER* pHandle, int nSprite, char flags)
{
    dassert(nSprite >= 0 && nSprite < kMaxSprites);
    spritetype* pSpr = &sprite[nSprite];

    pHandle->SetValue(1, pSpr->x);
    pHandle->SetValue(2, pSpr->y);
    pHandle->SetValue(3, pSpr->z);
    pHandle->SetValue(4, pSpr->sectnum);
    pHandle->SetValue(5, pSpr->statnum);
    pHandle->SetValue(6, pSpr->hitag);
    pHandle->SetValue(7, pSpr->lotag);
    pHandle->SetValue(8, pSpr->clipdist);
    pHandle->SetValue(9, pSpr->extra);

    pHandle->SetValue(10, pSpr->picnum);
    pHandle->SetValue(11, pSpr->shade);
    pHandle->SetValue(12, pSpr->pal);
    pHandle->SetValue(13, pSpr->xrepeat);
    pHandle->SetValue(14, pSpr->yrepeat);
    pHandle->SetValue(15, pSpr->xoffset);
    pHandle->SetValue(16, pSpr->yoffset);
    pHandle->SetValue(17, spriteGetSlope(nSprite));

    pHandle->SetValue(18, pSpr->cstat);
    pHandle->SetValue(19, pSpr->detail);
    pHandle->SetValue(20, pSpr->ang);
    pHandle->SetValue(21, pSpr->xvel);
    pHandle->SetValue(22, pSpr->yvel);
    pHandle->SetValue(23, pSpr->zvel);
    pHandle->SetValue(24, pSpr->owner);
}


void dlgXSpriteToDialog(DIALOG_HANDLER* pHandle, int nSprite, char flags)
{
    int nXSprite = sprite[nSprite].extra;
    dassert(nXSprite > 0 && nXSprite < kMaxXSprites);
    XSPRITE *pXSprite = &xsprite[nXSprite];

    pHandle->SetValue(1, sprite[nSprite].type);
    pHandle->SetValue(2, pXSprite->rxID);
    pHandle->SetValue(3, pXSprite->txID);
    pHandle->SetValue(4, pXSprite->state);
    pHandle->SetValue(5, pXSprite->command);

    pHandle->SetValue(6, pXSprite->triggerOn);
    pHandle->SetValue(7, pXSprite->triggerOff);
    pHandle->SetValue(8, pXSprite->busyTime);
    pHandle->SetValue(9, pXSprite->waitTime);
    pHandle->SetValue(10, pXSprite->restState);

    pHandle->SetValue(11, pXSprite->triggerPush);
    pHandle->SetValue(12, pXSprite->triggerVector);
    pHandle->SetValue(13, pXSprite->triggerImpact);
    pHandle->SetValue(14, pXSprite->triggerPickup);
    pHandle->SetValue(15, pXSprite->triggerTouch);
    pHandle->SetValue(16, pXSprite->triggerProximity);
    pHandle->SetValue(17, pXSprite->triggerSight);

    pHandle->SetValue(18, (pXSprite->unused3 & 0x0001) ? 1 : 0);
    pHandle->SetValue(19, (pXSprite->unused3 & 0x0002) ? 1 : 0);

    //pHandle->SetValue(18, pXSprite->triggerReserved1);
    //pHandle->SetValue(19, pXSprite->triggerReserved2);

    pHandle->SetValue(20, !((pXSprite->lSkill >> 0) & 1));
    pHandle->SetValue(21, !((pXSprite->lSkill >> 1) & 1));
    pHandle->SetValue(22, !((pXSprite->lSkill >> 2) & 1));
    pHandle->SetValue(23, !((pXSprite->lSkill >> 3) & 1));
    pHandle->SetValue(24, !((pXSprite->lSkill >> 4) & 1));
    pHandle->SetValue(25, !pXSprite->lS);
    pHandle->SetValue(26, !pXSprite->lB);
    pHandle->SetValue(27, !pXSprite->lC);
    pHandle->SetValue(28, !pXSprite->lT);

    pHandle->SetValue(29, pXSprite->decoupled);
    pHandle->SetValue(30, pXSprite->triggerOnce);
    pHandle->SetValue(31, pXSprite->locked);
    pHandle->SetValue(32, pXSprite->interruptable);
    pHandle->SetValue(33, pXSprite->dudeLockout);

    pHandle->SetValue(kSprDialogData1, pXSprite->data1);
    pHandle->SetValue(kSprDialogData2, pXSprite->data2);
    pHandle->SetValue(kSprDialogData3, pXSprite->data3);
    pHandle->SetValue(kSprDialogData4, pXSprite->data4);


    pHandle->SetValue(38, pXSprite->respawn);
    pHandle->SetValue(39, pXSprite->dudeFlag4);
    pHandle->SetValue(40, pXSprite->dudeDeaf);
    pHandle->SetValue(41, pXSprite->dudeGuard);
    pHandle->SetValue(42, pXSprite->dudeAmbush);
    
    // additional dude flags for modern features
    pHandle->SetValue(43, (pXSprite->unused1 & 0x01) != 0); // "STEALTH" must be set
    pHandle->SetValue(44, (pXSprite->unused1 & 0x02) == 0); // "IGNORE TOUCH" must be NOT set

    pHandle->SetValue(45, pXSprite->key);
    pHandle->SetValue(46, pXSprite->wave);
    pHandle->SetValue(47, sprite[nSprite].flags);
    pHandle->SetValue(48, pXSprite->lockMsg);
    pHandle->SetValue(49, pXSprite->dropItem);
}

void dlgDialogToXSprite(DIALOG_HANDLER* pHandle, int nSprite, char flags)
{
    int val, nXSprite = sprite[nSprite].extra;
    dassert(nXSprite > 0 && nXSprite < kMaxXSprites);
    XSPRITE *pXSprite = &xsprite[nXSprite];

    sprite[nSprite].type        = (short)pHandle->GetValue(1);;
    pXSprite->rxID              = pHandle->GetValue(2);
    pXSprite->txID              = pHandle->GetValue(3);
    pXSprite->state             = pHandle->GetValue(4);
    pXSprite->busy              = pXSprite->state << 16;
    pXSprite->command           = pHandle->GetValue(5);

    pXSprite->triggerOn         = pHandle->GetValue(6);
    pXSprite->triggerOff        = pHandle->GetValue(7);
    pXSprite->busyTime          = pHandle->GetValue(8);
    pXSprite->waitTime          = pHandle->GetValue(9);
    pXSprite->restState         = pHandle->GetValue(10);

    pXSprite->triggerPush       = pHandle->GetValue(11);
    pXSprite->triggerVector     = pHandle->GetValue(12);
    pXSprite->triggerImpact     = pHandle->GetValue(13);
    pXSprite->triggerPickup     = pHandle->GetValue(14);
    pXSprite->triggerTouch      = pHandle->GetValue(15);
    pXSprite->triggerProximity  = pHandle->GetValue(16);
    pXSprite->triggerSight      = pHandle->GetValue(17);
    if (pHandle->GetValue(18)) pXSprite->unused3 |= 0x01;
    else pXSprite->unused3 &= ~0x01;

    if (pHandle->GetValue(19)) pXSprite->unused3 |= 0x02;
    else pXSprite->unused3 &= ~0x02;
    //pXSprite->triggerReserved1    = pHandle->GetValue(18);
    //pXSprite->triggerReserved2    = pHandle->GetValue(19);


    pXSprite->lSkill            =
                                (!pHandle->GetValue(20) << 0) |
                                (!pHandle->GetValue(21) << 1) |
                                (!pHandle->GetValue(22) << 2) |
                                (!pHandle->GetValue(23) << 3) |
                                (!pHandle->GetValue(24) << 4);
    pXSprite->lS                = !pHandle->GetValue(25);
    pXSprite->lB                = !pHandle->GetValue(26);
    pXSprite->lC                = !pHandle->GetValue(27);
    pXSprite->lT                = !pHandle->GetValue(28);

    pXSprite->decoupled         = pHandle->GetValue(29);
    pXSprite->triggerOnce       = pHandle->GetValue(30);
    pXSprite->locked            = pHandle->GetValue(31);
    pXSprite->interruptable     = pHandle->GetValue(32);
    pXSprite->dudeLockout       = pHandle->GetValue(33);

    pXSprite->data1             = pHandle->GetValue(kSprDialogData1);
    pXSprite->data2             = pHandle->GetValue(kSprDialogData2);
    pXSprite->data3             = pHandle->GetValue(kSprDialogData3);

    val                         = pHandle->GetValue(kSprDialogData4);
    pXSprite->data4             = (val == -1) ? 65535 : val;

    pXSprite->respawn           = pHandle->GetValue(38);

    pXSprite->dudeFlag4         = pHandle->GetValue(39);
    pXSprite->dudeDeaf          = pHandle->GetValue(40);
    pXSprite->dudeGuard         = pHandle->GetValue(41);
    pXSprite->dudeAmbush        = pHandle->GetValue(42);
    
    (pHandle->GetValue(43) != 0) ? pXSprite->unused1 |= 0x01 : pXSprite->unused1 &= ~0x01;
    (pHandle->GetValue(44) == 0) ? pXSprite->unused1 |= 0x02 : pXSprite->unused1 &= ~0x02;

    pXSprite->key               = pHandle->GetValue(45);
    pXSprite->wave              = pHandle->GetValue(46);
    sprite[nSprite].flags       = pHandle->GetValue(47);
    pXSprite->lockMsg           = pHandle->GetValue(48);
    pXSprite->dropItem          = pHandle->GetValue(49);
    
    if (!gModernMap
        && pXSprite->command == 100
            && pXSprite->txID == 60 && pXSprite->txID == pXSprite->rxID)
                gModernMap = 1;
}

void dlgDialogToSprite(DIALOG_HANDLER* pHandle, int nSprite, char flags)
{
    int i;
    dassert(nSprite >= 0 && nSprite < kMaxSprites);
    spritetype *pSpr = &sprite[nSprite];

    pSpr->owner         = pHandle->GetValue(24);
    pSpr->zvel          = pHandle->GetValue(23);
    pSpr->yvel          = pHandle->GetValue(22);
    pSpr->xvel          = pHandle->GetValue(21);
    pSpr->ang           = pHandle->GetValue(20);
    pSpr->detail        = pHandle->GetValue(19);
    pSpr->cstat         = pHandle->GetValue(18);
    pSpr->yoffset       = pHandle->GetValue(16);
    pSpr->xoffset       = pHandle->GetValue(15);
    pSpr->yrepeat       = pHandle->GetValue(14);
    pSpr->xrepeat       = pHandle->GetValue(13);
    pSpr->pal           = pHandle->GetValue(12);
    pSpr->shade         = pHandle->GetValue(11);
    pSpr->picnum        = pHandle->GetValue(10);
    pSpr->extra         = pHandle->GetValue(9);
    pSpr->clipdist      = pHandle->GetValue(8);
    pSpr->type          = pHandle->GetValue(7);
    pSpr->hitag         = pHandle->GetValue(6);
    pSpr->z             = pHandle->GetValue(3);
    pSpr->y             = pHandle->GetValue(2);
    pSpr->x             = pHandle->GetValue(1);
    
    i = pHandle->GetValue(5);
    if (pSpr->statnum != i)
        sprStatnumSet(pSpr, i);
    
    i = pHandle->GetValue(4);
    if (pSpr->sectnum != i || pSpr->sectnum < 0)
        sprSectnumSet(pSpr, i);

    i = pHandle->GetValue(17);
    if (i && (pSpr->cstat & kSprRelMask) != kSprFloor)
        pSpr->cstat |= kSprFloor;

    spriteSetSlope(nSprite, i);
}

void dlgXSectorToDialog(DIALOG_HANDLER* pHandle, int nSector, char flags)
{
    int nXSector = sector[nSector].extra;
    int i, j;

    dassert(nXSector > 0 && nXSector < kMaxXSectors);
    XSECTOR *pXSector = &xsector[nXSector];

    pHandle->SetValue(kSectType,        sector[nSector].type);

    pHandle->SetValue(kSectRX,          pXSector->rxID);
    pHandle->SetValue(kSectTX,          pXSector->txID);
    pHandle->SetValue(kSectState,       pXSector->state);
    pHandle->SetValue(kSectCmd,         pXSector->command);

    pHandle->SetValue(kSectDecoupled,   pXSector->decoupled);
    pHandle->SetValue(kSectOnce,        pXSector->triggerOnce);
    pHandle->SetValue(kSectLocked,      pXSector->locked);
    pHandle->SetValue(kSectInterrupt,   pXSector->interruptable);
    pHandle->SetValue(kSectLockout,     pXSector->dudeLockout);

    pHandle->SetValue(kSectGoingOn,     pXSector->triggerOn);
    pHandle->SetValue(kSectBusyTimeOff, pXSector->busyTimeA);
    pHandle->SetValue(kSectBusyWaveOff, pXSector->busyWaveA);
    pHandle->SetValue(kSectWaitOff,     pXSector->reTriggerA);
    pHandle->SetValue(kSectWaitTimeOff, pXSector->waitTimeA);

    pHandle->SetValue(kSectGoingOff,    pXSector->triggerOff);
    pHandle->SetValue(kSectBusyTimeOn,  pXSector->busyTimeB);
    pHandle->SetValue(kSectBusyWaveOn,  pXSector->busyWaveB);
    pHandle->SetValue(kSectWaitOn,      pXSector->reTriggerB);
    pHandle->SetValue(kSectWaitTimeOn,  pXSector->waitTimeB);

    pHandle->SetValue(kSectTrPush,      pXSector->triggerPush);
    pHandle->SetValue(kSectTrWPush,     pXSector->triggerWallPush);
    pHandle->SetValue(kSectTrEnter,     pXSector->triggerEnter);
    pHandle->SetValue(kSectTrExit,      pXSector->triggerExit);

    // get values of first found setor sfx sprite
    for(i = headspritesect[nSector]; i != -1; i = nextspritesect[i])
    {
        if (sprite[i].type == kSoundSector && sprite[i].extra > 0)
        {
            for (j = 0; j < 4; j++)
                pHandle->SetValue(kSectSndOffOn + j, getDataOf(j, OBJ_SPRITE, i));

            break;
        }
    }

    // nothing found? set all zeros
    if (i == -1)
    {
        for (i = 0; i < 4; i++)
            pHandle->SetValue(kSectSndOffOn + i, 0);
    }

    pHandle->SetValue(kSectKey,     pXSector->key);
    pHandle->SetValue(kSectDepth,   pXSector->Depth);
    pHandle->SetValue(kSectUwater,  pXSector->underwater);
    pHandle->SetValue(kSectCrush,   pXSector->crush);

    pHandle->SetValue(kSectData,    pXSector->data);


    DIALOG_HANDLER dialog(&gMapedHud, dlgXSectorFX);
    dlgXSectorFXToDialog(&dialog, nSector);

}


void dlgDialogToXSector(DIALOG_HANDLER* pHandle, int nSector, char flags)
{
    int nXSector = sector[nSector].extra;
    dassert(nXSector > 0 && nXSector < kMaxXSectors);
    XSECTOR *pXSector = &xsector[nXSector];

    sector[nSector].type        = pHandle->GetValue(kSectType);
    pXSector->rxID              = pHandle->GetValue(kSectRX);
    pXSector->txID              = pHandle->GetValue(kSectTX);
    pXSector->state             = pHandle->GetValue(kSectState);
    pXSector->busy              = pXSector->state << 16;

    pXSector->command           = pHandle->GetValue(kSectCmd);

    pXSector->decoupled         = pHandle->GetValue(kSectDecoupled);
    pXSector->triggerOnce       = pHandle->GetValue(kSectOnce);
    pXSector->locked            = pHandle->GetValue(kSectLocked);
    pXSector->interruptable     = pHandle->GetValue(kSectInterrupt);
    pXSector->dudeLockout       = pHandle->GetValue(kSectLockout);

    pXSector->triggerOn         = pHandle->GetValue(kSectGoingOn);
    pXSector->busyTimeA         = pHandle->GetValue(kSectBusyTimeOff);
    pXSector->busyWaveA         = pHandle->GetValue(kSectBusyWaveOff);
    pXSector->reTriggerA        = pHandle->GetValue(kSectWaitOff);
    pXSector->waitTimeA         = pHandle->GetValue(kSectWaitTimeOff);

    pXSector->triggerOff        = pHandle->GetValue(kSectGoingOff);
    pXSector->busyTimeB         = pHandle->GetValue(kSectBusyTimeOn);
    pXSector->busyWaveB         = pHandle->GetValue(kSectBusyWaveOn);
    pXSector->reTriggerB        = pHandle->GetValue(kSectWaitOn);
    pXSector->waitTimeB         = pHandle->GetValue(kSectWaitTimeOn);

    pXSector->triggerPush       = pHandle->GetValue(kSectTrPush);
    pXSector->triggerWallPush   = pHandle->GetValue(kSectTrWPush);
    pXSector->triggerEnter      = pHandle->GetValue(kSectTrEnter);
    pXSector->triggerExit       = pHandle->GetValue(kSectTrExit);
    
    int i, x, y, z = sector[nSector].floorz;
    short cstat = 0;
    char found = 0;

    // delete all the sector sfx sprites in this sector
    for (i = headspritesect[nSector]; i >= 0;)
    {
        if (sprite[i].type != kSoundSector)
        {
            i = nextspritesect[i];
            continue;
        }
        
        // save info of first found sprite
        if (!found)
        {
            found = 1;
            x = sprite[i].x;
            y = sprite[i].y;
            z = sprite[i].z;
            cstat = sprite[i].cstat;
        }

        DeleteSprite(i);
        i = headspritesect[nSector];
    }

    // create new sector sfx sprite if values are not zero
    for (i = 0; i < 4; i++)
    {
        if (pHandle->GetValue(kSectSndOffOn + i) <= 0)
            continue;

        // set new coords if there was no old sprite found
        if (!found)
            avePointSector(nSector, &x, &y);

        int nSprite = InsertSprite(nSector, 0);
        dassert(nSprite >= 0 && nSprite < kMaxSprites);

        sprite[nSprite].x = x;
        sprite[nSprite].y = y;
        sprite[nSprite].z = z;

        ChangeSpriteSect(nSprite, nSector);


        spritetype* pSprite = &sprite[nSprite];
        int nXSprite = GetXSprite(nSprite);
        dassert(nXSprite >= 0 && nXSprite < kMaxXSprites && nXSprite == pSprite->extra);
        pSprite->type = kSoundSector;
        adjSpriteByType(pSprite);

        for (i = 0; i < 4; i++)
            setDataValueOfObject(OBJ_SPRITE, pSprite->index, i + 1, pHandle->GetValue(kSectSndOffOn + i));

        if (cstat != 0) pSprite->cstat = cstat;
        else if (sector[nSector].type > kSectorTeleport && sector[nSector].type <= kSectorRotate)
            pSprite->cstat |= kSprMoveForward; // if sector is movable, set kinetic movement stat

        break;
    }

    pXSector->key               = pHandle->GetValue(kSectKey);
    pXSector->Depth             = pHandle->GetValue(kSectDepth);
    pXSector->underwater        = pHandle->GetValue(kSectUwater);
    pXSector->crush             = pHandle->GetValue(kSectCrush);

    pXSector->data              = pHandle->GetValue(kSectData);

    DIALOG_HANDLER dialog(&gMapedHud, dlgXSectorFX);
    dlgDialogToXSectorFX(&dialog, nSector);
}

void dlgXSectorFXToDialog(DIALOG_HANDLER* pHandle, int nSector, char flags)
{
    int nXSector = sector[nSector].extra;
    dassert(nXSector > 0 && nXSector < kMaxXSectors);
    XSECTOR *pXSector = &xsector[nXSector];

    pHandle->SetValue(1, pXSector->shadeWave);
    pHandle->SetValue(2, pXSector->amplitude);
    pHandle->SetValue(3, pXSector->shadeFreq);
    pHandle->SetValue(4, pXSector->shadePhase);
    pHandle->SetValue(5, pXSector->shadeFloor);
    pHandle->SetValue(6, pXSector->shadeCeiling);
    pHandle->SetValue(7, pXSector->shadeWalls);
    pHandle->SetValue(8, pXSector->shadeAlways);

    pHandle->SetValue(9, pXSector->coloredLights);
    pHandle->SetValue(10, pXSector->ceilpal2);
    pHandle->SetValue(11, pXSector->floorpal2);

    pHandle->SetValue(12, pXSector->panVel);
    pHandle->SetValue(13, pXSector->panAngle);
    pHandle->SetValue(14, pXSector->panFloor);
    pHandle->SetValue(15, pXSector->panCeiling);
    pHandle->SetValue(16, pXSector->panAlways);
    pHandle->SetValue(17, pXSector->drag);

    pHandle->SetValue(18, pXSector->windVel);
    pHandle->SetValue(19, pXSector->windAng);
    pHandle->SetValue(20, pXSector->windAlways);

    pHandle->SetValue(21, pXSector->bobZRange);
    pHandle->SetValue(22, pXSector->bobTheta);
    pHandle->SetValue(23, pXSector->bobSpeed);
    pHandle->SetValue(24, pXSector->bobAlways);
    pHandle->SetValue(25, pXSector->bobFloor);
    pHandle->SetValue(26, pXSector->bobCeiling);
    pHandle->SetValue(27, pXSector->bobRotate);
    pHandle->SetValue(28, pXSector->damageType);
}

void dlgDialogToXSectorFX(DIALOG_HANDLER* pHandle, int nSector, char flags)
{
    int nXSector = sector[nSector].extra;
    dassert(nXSector > 0 && nXSector < kMaxXSectors);
    XSECTOR *pXSector = &xsector[nXSector];

    pXSector->shadeWave         = pHandle->GetValue(1);
    pXSector->amplitude         = pHandle->GetValue(2);
    pXSector->shadeFreq         = pHandle->GetValue(3);
    pXSector->shadePhase        = pHandle->GetValue(4);
    pXSector->shadeFloor        = pHandle->GetValue(5);
    pXSector->shadeCeiling      = pHandle->GetValue(6);
    pXSector->shadeWalls        = pHandle->GetValue(7);
    pXSector->shadeAlways       = pHandle->GetValue(8);

    pXSector->coloredLights     = pHandle->GetValue(9);
    pXSector->ceilpal2          = pHandle->GetValue(10);
    pXSector->floorpal2         = pHandle->GetValue(11);

    pXSector->panVel            = pHandle->GetValue(12);
    pXSector->panAngle          = pHandle->GetValue(13);
    pXSector->panFloor          = pHandle->GetValue(14);
    pXSector->panCeiling        = pHandle->GetValue(15);
    pXSector->panAlways         = pHandle->GetValue(16);
    pXSector->drag              = pHandle->GetValue(17);

    pXSector->windVel           = pHandle->GetValue(18);
    pXSector->windAng           = pHandle->GetValue(19);
    pXSector->windAlways        = pHandle->GetValue(20);

    pXSector->bobZRange         = pHandle->GetValue(21);
    
    if ((flags & 0x01) == 0)
        pXSector->bobTheta = pHandle->GetValue(22);
    
    pXSector->bobSpeed          = pHandle->GetValue(23);
    pXSector->bobAlways         = pHandle->GetValue(24);
    pXSector->bobFloor          = pHandle->GetValue(25);
    pXSector->bobCeiling        = pHandle->GetValue(26);
    pXSector->bobRotate         = pHandle->GetValue(27);
    pXSector->damageType        = pHandle->GetValue(28);
}



int dlgCopyObjectSettings(DIALOG_ITEM* pDialog, int nType, int nSrc, int nDst, char hglt)
{
    DIALOG_ITEM *pDlg, *pCpy, *pDst, *et, *ed, *es;
    int nSiz, i = LENGTH(gDialogInfo), n = 0; char ok = 0;
    DIALOG_HANDLER *hSrc, *hDst; DIALOG_INFO* pEntry;
    OBJECT_LIST objects; OBJECT* pObj;

    while(--i >= 0)
    {
        pEntry = &gDialogInfo[i];
        if (pEntry->dialog == pDialog && pEntry->objectType == nType)
            break;
    }

    if (i < 0)
        return -1;

    pDlg = pEntry->dialog;          // source dialog
    nSiz = (dlgCountItems(pDlg)+1) * sizeof(DIALOG_ITEM);

    pCpy = (DIALOG_ITEM*)malloc(nSiz);  // original dialog
    dassert(pCpy != NULL);

    pDst = (DIALOG_ITEM*)malloc(nSiz);  // will be changed on comparison
    dassert(pDst != NULL);

    switch(nType)
    {
        case OBJ_SPRITE:    GetXSprite(nSrc);   break;
        case OBJ_WALL:      GetXWall(nSrc);     break;
        case OBJ_SECTOR:    GetXSector(nSrc);   break;
    }

    // nasty trick to add checkboxes in the dialog
    // but keep the formatted labels of the source
    // object

    hSrc = new DIALOG_HANDLER(&gMapedHud, (DIALOG_ITEM*)pDlg);
    pEntry->objectToDialog(hSrc, nSrc, 0x00);
    hSrc->Paint(); // this forces format of readyLabel which is what we need

    // backup the source so we can use values later
    memcpy(pCpy, pDlg, nSiz);

    et = pDlg;
    while(et->type != CONTROL_END)
    {
        switch(et->type)
        {
            case ELT_SELECTOR:
            case CHECKBOX:
                // just make it to be an element selector
                et->type = ELT_SELECTOR;
                break;
            case HEADER:
            case LABEL:
                break;
            case DIALOG:
                // nested dialogs is not currently
                // supported so make it invisible
                if (et->readyLabel)
                {
                    if (et->readyLabel != et->formatLabel)
                        free(et->readyLabel);

                    et->formatLabel = "";
                    et->readyLabel = et->formatLabel;
                }
                et->enabled = 0;
                break;
            default:
                if (et->readyLabel)
                {
                    // make it to be an element selector and use
                    // the formatted text as a normal
                    // label

                    et->type = ELT_SELECTOR;
                    et->formatLabel = (char*)malloc(strlen(et->readyLabel)+1);
                    dassert(et->formatLabel != NULL);
                    sprintf(et->formatLabel, "%0.26s", et->readyLabel);
                    et->value = 0;
                }
                break;
        }

        et->pHelpFunc = NULL;
        et->flags = NO;
        et++;
    }

    gMapedHud.SetMsg("Select properties for copying from %s #%d:", gSearchStatNames[nType], nSrc);
    gMapedHud.DrawIt();

    if ((ok = hSrc->Edit()) != 0)
    {
        if (hglt)
        {
            if (nDst < 0 || Confirm("%s #%d in a highlight! Copy properties to the rest of objects?", gSearchStatNames[nType], nDst))
                hglt2List(&objects, 0, kHgltSector|kHgltPoint);
        }

        if (nDst >= 0 && !objects.Exists(nType, nDst))
            objects.Add(nType, nDst);

        for (pObj = objects.Ptr(); pObj->type != OBJ_NONE; pObj++)
        {
            if (pObj->type != pEntry->objectType)
                continue;

            switch(pObj->type)
            {
                case OBJ_SPRITE:    GetXSprite(pObj->index);    break;
                case OBJ_WALL:      GetXWall(pObj->index);      break;
                case OBJ_SECTOR:    GetXSector(pObj->index);    break;
            }

            memcpy(pDst, pCpy, nSiz);
            hDst = new DIALOG_HANDLER(&gMapedHud, pDst);
            pEntry->objectToDialog(hDst, pObj->index, 0x00);

            et = pDlg, ed = pDst, es = pCpy;
            while(et->type != CONTROL_END)
            {
                // was it selected in clipboard dialog?
                if (et->selected)
                    ed->value = es->value; // source -> destination

                et++, ed++, es++;
            }

            pEntry->dialogToObject(hDst, pObj->index, 0x00);
            delete(hDst);
            n++;
        }

        AutoAdjustSprites();
        CleanUp();
    }
    else
    {
        n = -1;
    }

    et = pDlg; es = pCpy;
    while(et->type != CONTROL_END)
    {
        if (et->type == ELT_SELECTOR && et->readyLabel)
        {
            switch(es->type)
            {
                case CHECKBOX:
                    break;
                default:
                    free(et->formatLabel); // don't forget to free this
                    break;
            }
        }

        es->selected = et->selected; // save selected state in source
        et++, es++;
    }

    // restore source dialog
    memcpy(pDlg, pCpy, nSiz);
    free(pCpy); free(pDst);
    return n;
}