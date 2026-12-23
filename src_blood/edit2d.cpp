/*********************************************************************************
///////////////////////////////////////////////////////////////////////////////////
// Copyright (C) 1996: Originally written by Peter Freese.
// Copyright (C) 2021: Updated by NoOne.
//
// This file is part of XMAPEDIT.
//
// XMAPEDIT is free software; you can redistribute it and/or
// modify it under the terms of the GNU General Public License version 2
// as published by the Free Software Foundation.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
//
// See the GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program; if not, write to the Free Software
// Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.
////////////////////////////////////////////////////////////////////////////////////
***********************************************************************************/
#include "common_game.h"
#include "xmpmaped.h"
#include "tracker.h"
#include "hglt.h"
#include "aadjust.h"
#include "xmpexplo.h"
#include "mapcmt.h"
#include "nnexts.h"


SCREEN2D gScreen2D;
DOOR_ROTATE* pGDoorR = NULL;
DOOR_SLIDEMARKED* pGDoorSM = NULL;
DOOR_ZMOTION* pGDoorZ = NULL;
CIRCLEWALL* pGCircleW = NULL;
LOOPSHAPE* pGLShape = NULL;
LOOPBUILD* pGLBuild = NULL;
SECTAUTOARC* pGArc = NULL;
LOOPSPLIT* pGLoopSplit = NULL;

short sectorhighlight;      // which sector mouse is inside in 2d mode
short pointdrag = -1;

void CIRCLEWALL::Start(int nWall, int x, int y)
{
    int i = LENGTH(coords);
    line    = nWall;
    count   = 6;
    cenx    = x;
    ceny    = y;

    while(--i >= 0)
    {
        coords[i].x = x;
        coords[i].y = y;
    }

    Setup(x, y);
}

void CIRCLEWALL::Stop()
{
    line = -1;
}

void CIRCLEWALL::Setup(int x, int y)
{
    int32_t x1, y1, x2, y2;
    int64_t ang1, ang2, angdif, radius;
    int64_t i, j;

    getWallCoords(line, &x1, &y1, &x2, &y2);
    adjustmark(&x,&y,line);

    i = dmulscale4(x -  x2, x1 - x, y1 - y, y  - y2);
    j = dmulscale4(y1 - y2, x1 - x, y1 - y, x2 - x1);

    if (j != 0)
    {
        cenx = ((x1 + x2) + scale(y1 - y2, i, j)) >> 1;
        ceny = ((y1 + y2) + scale(x2 - x1, i, j)) >> 1;

        ang1   = getangle(x1 - cenx, y1 - ceny);
        ang2   = getangle(x2 - cenx, y2 - ceny);
        angdif = (ang2 - ang1) & kAngMask;
        if (mulscale4(x - x1, y2 - y1) < mulscale4(x2 - x1, y - y1))
            angdif = -((ang1 - ang2) & kAngMask);

        i = cenx - x1; j = ceny - y1;
        radius = ksqrt(dmulscale4(i, i, j, j))<<2;

        for (i = 1; i < count; i++)
        {
            j = (ang1 + scale(i, angdif, count)) & kAngMask;
            x = cenx + mulscale14(sintable[(j + kAng90) & kAngMask], radius);
            y = ceny + mulscale14(sintable[j], radius);

            if (shift)
                helperDoGridCorrection(&x, &y);

            x = ClipRange(x, -boardWidth, boardWidth);
            y = ClipRange(y, -boardHeight, boardHeight);

            coords[i].x = x;
            coords[i].y = y;
        }

        coords[0].x = x1;   coords[count].x = x2;
        coords[0].y = y1;   coords[count].y = y2;
    }
}

void CIRCLEWALL::Draw(SCREEN2D* pScr)
{
    walltype* pWall = &wall[line];
    LINE2D lines[LENGTH(coords)];
    int i, x1, y1, x2, y2;
    char fc, bc;

    for (i = 0; i <= count; i++)
        memcpy(&lines[i], &coords[i], sizeof(coords[0])<<1);

    // finish the loop
    lines[count].x2 = lines[0].x1;
    lines[count].y2 = lines[0].y1;

    fc = pScr->ColorGet(kColorGrey26);
    if (pScr->prefs.useTransluc)
    {
        gfxTranslucency(1);
        pScr->FillPolygon(lines, i, fc, 1);
        gfxTranslucency(0);
    }
    else
    {
        pScr->FillPolygon(lines, i, fc);
    }

    while(--i > 0)
    {
        x1 = pScr->cscalex(coords[i].x);    x2 = pScr->cscalex(coords[i-1].x);
        y1 = pScr->cscaley(coords[i].y);    y2 = pScr->cscaley(coords[i-1].y);

        fc = pScr->GetWallColor(line, false);
        pScr->DrawLine(x1, y1, x2, y2,  fc, pWall->cstat & kWallBlock);

        fc = pScr->ColorGet(kColorGrey28);
        bc = pScr->ColorGet(kColorBrown);
        pScr->DrawVertex(x1, y1, fc, bc, pScr->vertexSize);
        pScr->DrawVertex(x2, y2, fc, bc, pScr->vertexSize);
    }

    x1 = pScr->cscalex(cenx); y1 = pScr->cscaley(ceny);
    pScr->DrawIconCross(x1, y1, pScr->ColorGet(kColorYellow), 6);

}

void CIRCLEWALL::Insert()
{
    int nSectA = sectorofwall(line);
    int nSectB = -1;
    int i, j;

    if ((j = wall[line].nextwall) >= 0)
        nSectB = sectorofwall(j);

    i = count;
    while(--i > 0)
    {
        j = rngok(wall[line].nextwall, 0, line);
        insertPoint(line,coords[i].x, coords[i].y);
        line += j;
    }

    if (nSectA >= 0 && nSectB >= 0)
    {
        sectContentsTransfer(nSectA, nSectB, ED32_Inside, TRANSF_LOOP);
        sectContentsTransfer(nSectB, nSectA, ED32_Inside, TRANSF_LOOP);
    }

    CleanUp();
}

char allWallsOfSectorInHglt(int nSect)
{
    int s, e;
    getSectorWalls(nSect, &s, &e);
    while(s <= e)
    {
        if (!TestBitString(hgltwall, s++))
            return 0;
    }

    return 1;

}

int countSpritesAt(int x, int y)
{
    int i, j = 0, k = 0;
    for (i = 0; k < numsprites && i < kMaxSprites; i++)
    {
        if (sprite[i].statnum >= kMaxStatus) continue;
        else if (sprite[i].x == x && sprite[i].y == y) j++;
        k++;
    }

    return j;
}

int findUnusedChannel(DIALOG_ITEM* dialog) {

    BOOL used[1024];
    int i, s, e;

    // search in objects...
    collectUsedChannels(used);

    // search in dialog...
    if (dialog != NULL && dialog != dlgXSectorFX)
    {
        int nType = dialog->value;
        for (DIALOG_ITEM *control = dialog; control->type != CONTROL_END; control++)
        {
            // get rx and tx id fields
            if (control->tabGroup < 2) continue;
            else if (control->tabGroup == 2 || control->tabGroup == 3) used[control->value] = TRUE;
            else if (dialog != dlgXSprite) // below must be a sprite dialog
                break;

            // data fields
            if (nType == kModernRandomTX || nType == kModernSequentialTX)
            {
                if (control->tabGroup < kSprDialogData1) continue;
                if (chlRangeIsFine(control->value)) used[control->value] = TRUE;
                if (control->tabGroup >= kSprDialogData4)
                    break;
            }
        }
    }

    // get first unused channel
    for(i = 100; i < LENGTH(used); i++)
    {
        if (!used[i])
            return i;
    }

    return -1;
}

int findUnusedPath(DIALOG_ITEM* dialog, DIALOG_ITEM *control) {


    BOOL FOUND;
    int i = 0, id = -1, j = 0;
    control = control;

    id = 0;
    while(id < 32767) {

        // search in dialog...
        if (dialog == dlgXSprite) {

            FOUND = FALSE;
            for (DIALOG_ITEM *control = dialog; control->type != CONTROL_END; control++) {

                if (control->tabGroup < kSprDialogData1) continue;
                else if (id == control->value) {
                    FOUND = TRUE;
                    break;
                }

                if (control->tabGroup >= kSprDialogData2)
                    break;
            }

            if (FOUND) {
                id++; continue;
            }

        }

        // search in objects
        for (i = headspritestat[kStatPathMarker]; i != -1; i = nextspritestat[i]) {
            if (sprite[i].extra <= 0 || sprite[i].type != kMarkerPath) continue;

            XSPRITE* pXSpr = &xsprite[sprite[i].extra];
            if (pXSpr->data1 == id || pXSpr->data2 == id)
                break;

        }

        if (i == -1)
            return id;

        id++;

    }

    return -1;
}

int findUnusedStack()
{
    IDLIST ustack(true), lstack(true);
    int i = numsectors, n, s, e;
    spritetype* pSpr;
    walltype* pWall;

    while(--i >= 0) // collect all the stack data
    {
        getSectorWalls(i, &s, &e);
        while(s <= e)
        {
            pWall = &wall[s++];
            if (pWall->extra > 0 && pWall->type == kWallStack)
            {
                n = xwall[pWall->extra].data;
                if (!ustack.Exists(n))      ustack.Add(n);
                else if (!lstack.Exists(n)) lstack.Add(n);
            }
        }

        for (s = headspritesect[i]; s >= 0; s = nextspritesect[s])
        {
            pSpr = &sprite[s];
            if (pSpr->extra > 0 && irngok(pSpr->type, kMarkerLowLink, kMarkerLowGoo) && pSpr->type != kMarkerWarpDest)
            {
                n = xsprite[pSpr->extra].data1;
                if (!ustack.Exists(n))      ustack.Add(n);
                else if (!lstack.Exists(n)) lstack.Add(n);
            }
        }
    }

    for (i = 0; i < 32768; i++) // search for free id
    {
        if (!ustack.Exists(i) || !lstack.Exists(i))
            return i;
    }

    return -1;

}

void getclosestpointonwall(int x, int y, int nWall, int *nx, int *ny)
{
    int32_t x1, y1, x2, y2;
    int64_t dx, dy, i, j;

    *nx = *ny = 0;
    if (nWall >= 0)
    {
        getWallCoords(nWall, &x1, &y1, &x2, &y2);
        dx = x2 - x1; dy = y2 - y1;

        i = dx*(x-x1) + dy*(y-y1);
        if (i <= 0)
        {
            *nx = x1;
            *ny = y1;
            return;
        }

        j = dx*dx + dy*dy;
        if (i >= j)
        {
            *nx = x2;
            *ny = y2;
            return;
        }

        i=((i<<15)/j)<<15;
        *nx = x1 + mulscale30r(dx,i);
        *ny = y1 + mulscale30r(dy,i);
    }
}

int getlinehighlight(int nTresh, int x, int y, int nZoom)
{
    int i, dst, dist, closest, xi, yi;
    dist = divscale14(nTresh, nZoom);
    closest = -1;

    for (i = 0; i < numwalls; i++)
    {
        int lx = wall[wall[i].point2].x - wall[i].x;
        int ly = wall[wall[i].point2].y - wall[i].y;
        int qx = x - wall[i].x;
        int qy = y - wall[i].y;

        // is point on wrong side of wall?
        if ( qx * ly > qy * lx )
            continue;

        int num = dmulscale(qx, lx, qy, ly, 4);
        int den = dmulscale(lx, lx, ly, ly, 4);

        if (num <= 0 || num >= den)
            continue;

        xi = wall[i].x + scale(lx, num, den);
        yi = wall[i].y + scale(ly, num, den);
        dst = approxDist(xi - x, yi - y);

        if (dst <= dist)
        {
            dist = dst;
            closest = i;
        }
    }

    return closest;
}


int getpointhighlight(int nTresh, int x, int y, int nZoom, char flags)
{
    if ((flags & 0x03) == 0x03)
        return -1;
    
    int closest = divscale14(nTresh, nZoom);
    int nSect = -1, i = 0, n = -1;
    int d, s, e;
    
    char chkSprites = (flags & 0x01) == 0;
    char chkWalls   = (flags & 0x02) == 0;
    
    for (i = 0; i < numsectors; i++)
    {
        for (s = headspritesect[i]; s >= 0; s = nextspritesect[s])
        {
            if (chkSprites)
            {
                // last closest sprite
                if ((d = approxDist(x - sprite[s].x, y - sprite[s].y)) <= closest)
                {
                    n = s | 0x4000;
                    closest = d;
                    nSect = i;
                }
            }
        }
        
        if (chkWalls)
        {
            getSectorWalls(i, &s, &e);
            while(s <= e)
            {
                if ((d = approxDist(x - wall[s].x, y - wall[s].y)) < closest)
                {
                    closest = d;
                    nSect = i;
                    n = s;
                }

                s++;
            }
        }
    }

    if (n >= 0 && (n & 0xc000) == 0 && sectorhighlight >= 0 && nSect != sectorhighlight)
    {
        getSectorWalls(sectorhighlight, &s, &e);
        while(s <= e)
        {
            if ((d = approxDist(x - wall[s].x, y - wall[s].y)) <= closest)
            {
                closest = d;
                n = s;
            }

            s++;
        }
    }

    return n;
}

int getSectOf(int nType, int nID)
{
    switch(nType)
    {
        case OBJ_WALL:
        case OBJ_MASKED:
            return sectorofwall(nID);
        case OBJ_SPRITE:
            return sprite[nID].sectnum;
        case OBJ_FLOOR:
        case OBJ_CEILING:
        case OBJ_SECTOR:
            return nID;
    }

    return -1;
}

void ProcessInput2D( void )
{
    static int capstat = 0, capx = 0, capy = 0;
    int x, y, j = 0, k = 0, i = 0, nSect = -1;
    int nStat, nThick, s, e; char* msg;
    int r;
    
    static struct
    {
        int zto, zbo;
        int zt, zb;
        int hg;
    }
    drag;
    
    drag.zto = 0x80000000;
    drag.zbo = 0x80000000;
    
    char cSpr, fSpr;
    
    static int hgltType2 = 0;
    static TIMER hgltCtrlTime;

    INPUTPROC* pInput;

    short *hgltcntptr = NULL;
    short ACTION = -1, id[2];
    char keyhold = 0;

    gMouse.Read();
    searchx = ClipRange(searchx + gMouse.dX2, gMouse.left, gMouse.right);
    searchy = ClipRange(searchy + gMouse.dY2, gMouse.top,  gMouse.bottom);

    gScreen2D.GetPoint(searchx, searchy, &x, &y);

    if (!(gMouse.buttons & 1) || sectorhighlight < 0)
        updatesector(x, y, &sectorhighlight);


    // !!! for build.c
    mousxplc = x; mousyplc = y;

    if (gMouse.hold & 2)
    {
        cursectnum = sectorhighlight;
        searchx = gScreen2D.view.wcx;
        searchy = gScreen2D.view.wcy;
        posx = x;
        posy = y;
    }

    gMouse.X = searchx;
    gMouse.Y = searchy;
    gMouse.Draw();


    linehighlight = getlinehighlight(gMisc.hgltTreshold, x, y, zoom);
    if (!(gMouse.buttons & 5))
    {
        cmthglt = gCommentMgr.ClosestToPoint(gMisc.hgltTreshold, x, y, zoom);
        i = pointhighlight = getpointhighlight(gMisc.hgltTreshold, x, y, zoom);
        if (linehighlight < 0 && i >= 0 && (i & 0x4000) == 0)
        {
            if (wall[i].nextwall >= 0 && sectorofwall(i) != sectorhighlight)
            {
                linehighlight = wall[i].nextwall;
            }
            else
            {
                linehighlight = i;
            }
        }
    }

    if (!gPreviewMode && pointhighlight >= 0 && (pointhighlight & 0x4000) != 0)
    {
        j = pointhighlight & 0x3FFF;
        gScreen2D.data.sprUnderCursor = countSpritesAt(sprite[j].x, sprite[j].y);
        if (gScreen2D.data.sprUnderCursor > 1 && alt && gMouse.wheel)
        {
            if (totalclock >= gTimers.mouseWheelTimer1)
            {
                if ((i = nextSpriteAt(sprite[j].x, sprite[j].y, j, gMouse.wheel < 0)) >= 0)
                {
                    scrSetMessage("Focus on sprite #%d at X=%d, Y=%d", sprite[i].index, sprite[i].x, sprite[i].y);
                    ChangeSpriteSect(sprite[i].index, sprite[i].sectnum); // put sprite in bottom of the spritesect array
                    BeepOk();
                }
                    
                gTimers.mouseWheelTimer1 = totalclock + 32;
            }

            // get new pointhighlight on next call?
            return;
        }
    }

    if (gMouse.wheel < 0 | keystatus[KEY_A])
    {
        if (gMouse.wheel < 0 | !((ctrl && shift) | (ctrl && !shift)))
            zoom = ClipHigh(zoom + gFrameTicks * (zoom/0x18), 0x010000);
    }
    else if (gMouse.wheel > 0 | keystatus[KEY_Z])
    {
        if (gMouse.wheel > 0 | !((ctrl && shift) | (ctrl && !shift)))
            zoom = ClipLow(zoom  - gFrameTicks * (zoom/0x18), 0x00020);
    }

    if (grid > 0)
        doAutoGrid();

    if (!gPreviewMode)
    {
        if (cmthglt >= 0)
        {
            if (gMouse.press & 4)
            {
                gMouse.press &= ~4;
            }
            else if (gMouse.hold & 4)
            {
                if ((cmthglt & 0xc000) == 0)
                    gCommentMgr.SetXYBody(cmthglt, x, y);
                else
                    gCommentMgr.SetXYTail(cmthglt & 0x3FFF, x, y);
            }
            else if (gMouse.release & 4)
            {
                asksave = 1;
            }
        }

        if (gMouse.hold & 1)
        {
            helperDoGridCorrection(&x, &y);

            if (pGLShape == NULL)
            {
                pointdrag = -1;
                if (pointhighlight >= 0 && !irngok(capstat, 1, 2))
                {
                    int x1, y1, x2, y2;
                    char gotit = 0;
                    
                    if ((pointhighlight & 0xc000) == 0)
                    {
                        searchstat = OBJ_WALL;
                        searchwall = pointhighlight;
                        j = sectorofwall(searchwall);
                        
                        x1 = wall[searchwall].x;
                        y1 = wall[searchwall].y;
                    }
                    else
                    {
                        searchstat = OBJ_SPRITE;
                        searchwall = pointhighlight & 16383;
                        j = sprite[searchwall].sectnum;
                        
                        x1 = sprite[searchwall].x;
                        y1 = sprite[searchwall].y;
                    }
                    
                    // Don't allow to drag points that are
                    // too close to the highlighted
                    // sectors
                    
                    for (i = 0; i < highlightsectorcnt && !gotit; i++)
                    {
                        nSect = highlightsector[i];
                        gotit = (nSect == j);
                        
                        if (capstat == 3)
                            continue; // already dragging point
                        
                        gotit = ED32_Inside(x, y, nSect);
                        
                        getSectorWalls(nSect, &s, &e);
                        while(s <= e && !gotit)
                        {
                            getclosestpointonwall(x1, y1, s, &x2, &y2);
                            gotit = (approxDist(x2-x1, y2-y1) <= 80);
                            s++;
                        }
                        
                        for (s = headspritesect[nSect]; s >= 0 && !gotit; s = nextspritesect[s])
                            gotit = (approxDist(sprite[s].x-x1, sprite[s].y-y1) <= 80);
                    }
                    
                    if (!gotit)
                        pointdrag = pointhighlight, capstat = 3;
                }

                if (pointdrag >= 0)
                {
                    if (hgltCheck(searchstat, searchwall) >= 0)
                    {
                        if (searchstat == OBJ_SPRITE)
                        {
                            x -= sprite[searchwall].x;
                            y -= sprite[searchwall].y;
                        }
                        else
                        {
                            x -= wall[searchwall].x;
                            y -= wall[searchwall].y;
                        }
                        
                        if (hgltWallCount())
                        {
                            if (!shift)
                            {
                                i = numsectors;
                                while(--i >= 0)
                                {
                                    if (!allWallsOfSectorInHglt(i))
                                        continue;
                                    
                                    // a hack to keep sectors panning correctly
                                    // see fixupPan() function to understand it
                                    if (!gridlock || !irngok(grid, 1, 6))
                                        doGridCorrection(&x, &y, 6);
                                    
                                    for (j = 0; j <= i; j++)
                                        if (allWallsOfSectorInHglt(j))
                                            sectChgXY(j, x, y, 0x01);
                                        
                                    break;
                                }
                            }
                            
                            for (i = 0; i < highlightcnt; i++)
                            {
                                j = highlight[i];
                                if ((j & 0xc000) == 0)
                                {
                                    if (shift
                                        || (!shift && !allWallsOfSectorInHglt(sectorofwall(j))))
                                            wall[j].x += x, wall[j].y += y;
                                }
                            }
                        }
                        
                        if (hgltSprCount())
                        {
                            if (drag.zto == 0x80000000)
                            {
                                hgltSprGetZOffsets(&drag.zto, &drag.zbo); // keep z-offsets
                                hgltSprGetZEdges(&drag.zt, &drag.zb);
                                drag.hg = klabs(drag.zb - drag.zt);
                            }
                            
                            for (i = 0; i < highlightcnt; i++)
                            {
                                if ((highlight[i] & 0xC000) == 0)
                                {
                                    drag.hg = -1; // do not change z of sprites
                                    continue;
                                }
                                
                                j = highlight[i] & 0x3FFF;
                                sprite[j].x += x, sprite[j].y += y;
                            }
                        }
                    }
                    else if (searchstat == OBJ_SPRITE)
                    {
                        spritetype* pSpr =& sprite[searchwall];

                        if (drag.zto == 0x80000000)
                        {
                            sprGetZOffsets(pSpr->index, &drag.zto, &drag.zbo); // keep z-offsets
                            GetSpriteExtents(pSpr, &drag.zt, &drag.zb);
                            drag.hg = klabs(drag.zb - drag.zt);
                        }

                        pSpr->x = x; pSpr->y = y;
                        sprFixSector2(pSpr, sectorhighlight);

                        if (linehighlight >= 0 && alt)
                        {
                            getclosestpointonwall(pSpr->x, pSpr->y, linehighlight, &x, &y);
                            if (sectorofwall(linehighlight) == pSpr->sectnum)
                                pSpr->ang = (GetWallAngle(linehighlight) + kAng90) & kAngMask;
                        }
                    }
                    else if (shift & 0x01)
                    {
                         wall[searchwall].x = x;
                         wall[searchwall].y = y;
                    }
                    else // drag all wall points at same xy
                    {
                        dragpoint(searchwall, x, y);
                    }
                }
                else if (highlightsectorcnt > 0)
                {
                    if (!capstat) // capture mouse coords first
                    {
                        for (i = 0; i < highlightsectorcnt; i++)
                        {
                            // check mouse coords because sectorhighlight could be wrong (ROR is a fine example)
                            if (ED32_Inside(mousxplc, mousyplc, highlightsector[i]) <= 0) continue;
                            capx = x, capy = y;
                            capstat = 1;
                            break;
                        }
                    }
                    else if (irngok(capstat, 1, 2)) // drag
                    {
                        // a hack to keep sectors panning correctly
                        // see fixupPan() function to understand it
                        if (!shift && (!gridlock || !grid || grid > 6))
                            doGridCorrection(&x, &y, 6);

                        x-=capx, y-=capy; capx+=x, capy+=y;
                        hgltSectCallFunc(sectChgXY, x, y, (shift) ? 0x02 : 0x03);
                        if (capstat == 1)
                            hgltSectDetach(), capstat++;

                        if (hgltCheck(OBJ_SECTOR, startsectnum) >= 0)
                            startposx+=x, startposy+=y;
                    }
                }
                else if (!capstat && highlightcnt <= 0 && !(alt & 0x02)) // highlight walls/sprites
                {
                    shift |= 0x02;
                }
            }
            else if (!capstat)
            {
                // create shape loop
                pGLShape->Start(sectorhighlight, x, y);
                capstat = 1;
            }
        }
        else if (gMouse.press & 4)
        {
            getHighlightedObject();

            id[0] = id[1] = -1;
            switch (searchstat)
            {
                case OBJ_SPRITE:
                case OBJ_WALL:
                    if (!(shift & 0x01))
                    {
                        hgltReset(kHgltSector); // reset highlight sectors
                        switch (searchstat) {
                            case OBJ_WALL:
                                // need a wall point here
                                if (linehighlight >= 0)
                                {
                                    id[0] = linehighlight;
                                    id[1] = wall[linehighlight].point2;
                                    
                                    if ((pointhighlight & 0xc000) == 0)
                                    {
                                        id[0] = pointhighlight;
                                        id[1] = -1;
                                        break;
                                    }
                                    else
                                    {
                                        scrSetMessage("Must select wall point.");
                                        break;
                                    }
                                }
                                // no break
                            case OBJ_SPRITE:
                                id[0] = searchwall;
                                break;
                        }
                        break;
                    }
                    else if ((searchsector = getSector()) == -1) break;
                    else searchstat = OBJ_FLOOR; // convert to sector
                    // no break
                case OBJ_FLOOR:
                    if (!(shift & 0x01)) break;
                    hgltReset(kHgltPoint); // reset highlight points
                    searchstat = OBJ_SECTOR; // for names
                    id[0] = searchsector;
                    break;
            }

            if (Beep(id[0] >= 0))
            {
                int nSect, ms, me;
                int cnt = 0;

                if (ctrl && (nSect = getSectOf(searchstat, id[0])) >= 0)
                {
                    if (alt)
                        hgltReset(kHgltPoint);

                    switch (searchstat)
                    {
                        case OBJ_WALL:
                            sectLoopMain(nSect, &ms, &me);
                            if (irngok(id[0], ms, me))    getSectorWalls(nSect, &s, &e);
                            else                          loopGetWalls(id[0], &s, &e);

                            for (i = s; i <= e && hgltCheck(searchstat, i) >= 0; i++);

                            ACTION = (i <= e);
                            for (i = s; i <= e; i++)
                                cnt += ((ACTION) ? hglt2dAdd(searchstat, i) : hglt2dRemove(searchstat, i));

                            break;
                        case OBJ_SPRITE:
                            for (i = headspritesect[nSect]; i >= 0
                                && hgltCheck(searchstat, i) >= 0; i = nextspritesect[i]);

                            ACTION = (i >= 0);
                            for (i = headspritesect[nSect]; i >= 0; i = nextspritesect[i])
                                cnt += ((ACTION) ? hglt2dAdd(searchstat, i) : hglt2dRemove(searchstat, i));

                            break;
                    }
                }
                else if (id[0] >= 0 && id[1] >= 0)
                {
                    for (i = 0; i < 2 && hgltCheck(searchstat, id[i]) >= 0; i++);
                    
                    ACTION = (i < 2);
                    for (i = 0; i < 2; i++)
                        cnt += ((ACTION) ? hglt2dAdd(searchstat, id[i])
                                            : hglt2dRemove(searchstat, id[i]));
                }
                else
                {
                    ACTION = (hgltCheck(searchstat, id[0]) < 0);
                    cnt = (ACTION) ? hglt2dAdd(searchstat, id[0])
                                        : hglt2dRemove(searchstat, id[0]);
                }
                
                scrSetMessage
                (
                    "%d %s(s) has been %s a highlight.",
                    cnt,
                    gSearchStatNames[searchstat],
                    (ACTION) ? "added in" : "removed from"
                );

                asksave = 1;
                Beep(cnt);
            }
        }
        else if (gMouse.release & 1)
        {
            capstat = 0;

            if (pGLShape == NULL)
            {
                if (pointdrag >= 0)
                    asksave = 1;

                if (highlightsectorcnt > 0)
                    hgltSectAttach(), asksave = 1;

                j = pointdrag;
                ChangeWallLoopSect((j & 0xc000) ? -1 : j, !shift);

                if ((j & 0xc000) == 0)
                {
                    int x1, y1, x2, y2, x3, y3;
                    int nNext;

                    getWallCoords(j, &x3, &y3);
                    worldSprCallFunc(sprFixSector, 0x01);

                    if (wall[j].nextwall < 0 && (j = sectorofwall(j)) >= 0)
                        sectAttach(j);

                    IDLIST node(1); // fix repeats for walls
                    collectWallsOfNode(&node, pointdrag, 0x01);
                    for (int32_t* p = node.First(); *p >= 0; p++)
                    {
                        if ((wall[*p].cstat & kWallMoveMask) == 0) // skip kinetic motion marked
                            fixrepeats(*p);
                    }

                    i = numwalls;
                    while(--i >= 0)
                    {
                        getWallCoords(i, &x1, &y1, &x2, &y2);
                        if ((x1 == x2 && y1 == y2) && ((x3 == x1 && y3 == y1) || (x3 == x2 && y3 == y2)))
                            deletePoint(i);
                    }
                }
                else if (j >= 0 && drag.zto != 0x80000000)
                {
                    spritetype* pSpr = &sprite[pointdrag & 0x3FFF];
                    
                    if (sprInHglt(pSpr->index) && hgltSprCount() > 1)
                    {
                        if (drag.hg >= 0)
                        {
                            hgltSprCallFunc(sprFixSector2, sectorhighlight);
                            
                            fSpr = ((drag.hg == 0 || klabs(drag.zbo) < drag.hg) && drag.zbo >= -256);
                            cSpr = ((drag.hg == 0 || klabs(drag.zto) < drag.hg) && drag.zto <= +256);
                            j = ClipLow(drag.hg>>2, 128);
                            
                            if ((fSpr && cSpr) || (!fSpr && !cSpr)) hgltSprClamp(-j, j, 0x03);
                            else if (fSpr)                          hgltSprPutOnFloor(drag.zbo);
                            else if (cSpr)                          hgltSprPutOnCeiling(klabs(drag.zto));
                        }
                    }
                    else
                    {
                        fSpr = ((drag.hg == 0 || klabs(drag.zbo) < drag.hg) && drag.zbo >= -256);
                        cSpr = ((drag.hg == 0 || klabs(drag.zto) < drag.hg) && drag.zto <= +256);
                        j = ClipLow(drag.hg>>2, 128);
                        
                        if ((fSpr && cSpr) || (!fSpr && !cSpr))     clampSprite(pSpr, 0x03, -j, j);
                        else if (fSpr)                              sprPutOnFloor(pSpr, drag.zbo);
                        else if (cSpr)                              sprPutOnCeil(pSpr, klabs(drag.zto));
                    }
                }

                drag.zto = drag.zbo = 0x80000000;
                pointdrag = -1;
            }
        }

        if (pointdrag < 0)
        {
            if (alt & 0x02)
            {
                hgltReset(kHgltPoint);
                hgltType = keyhold = 0;
                if (!vel)
                    hgltType = kHgltSector, keyhold = 1;
            }
            else if (shift & 0x02)
            {
                hgltReset(kHgltSector);
                hgltType = keyhold = 0;
                if (!vel)
                {
                    if (ctrl)
                    {
                        if (hgltCtrlTime.Pass())
                            hgltType2 = IncRotate(hgltType2, 3), BeepOk();
                        
                        hgltCtrlTime.Set(4);
                    }

                    switch(hgltType2)
                    {
                        case 0: hgltType = kHgltPoint;  break;
                        case 1: hgltType = kHgltSprite; break;
                        case 2: hgltType = kHgltWall;   break;
                    }
                    
                    keyhold = 1;
                }
            }
        }

        if (hgltType)
        {
            msg = buffer;
            strcpy(msg, "Ranged highlight: ");
                
            hgltcntptr = (hgltType & kHgltPoint)
                    ? &highlightcnt : &highlightsectorcnt;

            if (keyhold)
            {
                if (*hgltcntptr == 0)
                {
                    hgltx2 = mousxplc, hglty2 = mousyplc;
                }
                else
                {
                    hgltReset();
                    hgltx2 = mousxplc, hglty2 = mousyplc;
                    hgltx1 = mousxplc, hglty1 = mousyplc;
                    *hgltcntptr = 0;
                }
                
                if (hgltType & kHgltPoint)
                {
                    if (hgltType & kHgltSprite)
                        strcat(msg, "sprites");
                    
                    if (hgltType & kHgltWall)
                    {
                        if (hgltType & kHgltSprite)
                            strcat(msg, " and ");
                        
                        strcat(msg, "walls");
                    }
                }
                else
                    strcat(msg, "sectors");
                
                gMapedHud.SetMsgImp(16, "%s (X1:%d, Y1:%d, X2:%d, Y2:%d).", msg, hgltx1, hglty1, hgltx2, hglty2);
            }
            else if (*hgltcntptr == 0)
            {
                if (hgltx1 > hgltx2) swapValues(&hgltx1, &hgltx2);
                if (hglty1 > hglty2) swapValues(&hglty1, &hglty2);

                if ((i = hglt2dAddInXYRange(hgltType, hgltx1, hglty1, hgltx2, hglty2)) > 0)
                {
                    gMapedHud.SetMsgImp(128, "%s %d objects were highlighted.", msg, i);
                    BeepOk();
                }
                
                hgltType = 0;
                asksave = 1;
                
                if (i == 0)
                    *hgltcntptr = -1;
            }
        }

        if (pGLBuild)
        {
            msg = buffer;
            msg+=sprintf(buffer, "Sector draw:");

            helperDoGridCorrection(&x, &y);

            if (shift)
            {
                if (pointhighlight >= 0 && (pointhighlight & 0xc000) == 0)
                    getWallCoords(pointhighlight, &x, &y);
                else if (linehighlight >= 0)
                    getclosestpointonwall(x, y, linehighlight, &x, &y);
            }
            
            pGLBuild->Setup(x, y);
            if ((nStat = pGLBuild->StatusGet()) >= 0)
            {
                msg+=sprintf(msg, " Press SPACE to");
                
                if (ctrl
                    && (irngok(nStat, 1, 2) || nStat == 8))
                        nStat = 0;
                
                switch(nStat)
                {
                    case 0:
                        gMapedHud.SetMsgImp(16, "%s insert or BACKSPACE to remove a point", buffer);
                        break;
                    case 1:
                    case 10:
                        gMapedHud.SetMsgImp(16, "%s split one or more sectors", buffer);
                        break;
                    case 2:
                        gMapedHud.SetMsgImp(16, "%s insert points on walls", buffer);
                        break;
                    case 8:
                        gMapedHud.SetMsgImp(16, "%s split one or more sectors and insert points", buffer);
                        break;
                    case 3:
                        gMapedHud.SetMsgImp(16, "%s insert solid wall loop", buffer);
                        break;
                    case 4:
                    case 5:
                    case 7:
                        gMapedHud.SetMsgImp(16, "%s create new sector", buffer);
                        break;
                    case 6:
                        gMapedHud.SetMsgImp(16, "%s auto-complete loop and create new sector", buffer);
                        break;
                }

                switch(key)
                {
                    case KEY_SPACE:
                        switch(nStat)
                        {
                            case 0:
                                pGLBuild->AddPoint(x, y);
                                BeepOk();
                                break;
                            default:
                                pGLBuild->Make();
                                DELETE_AND_NULL(pGLBuild);
                                updatesector(posx, posy, &cursectnum);
                                BeepOk();
                                break;
                        }
                        key = 0;
                        break;
                }

            }
            else if ((msg = retnCodeCheck(nStat, gLoopBuildErrors)) != NULL)
            {
                gMapedHud.SetMsgImp(16, "%s %s", buffer, msg);
            }
        }
        else if (pGLShape)
        {
            msg = buffer;
            msg+=sprintf(buffer, "Loop shape:");

            OBJECT obj;
            obj.type = somethingintab; obj.index = tempidx;
            if (pGLShape->SectorGet() >= 0 && sectorhighlight >= 0)
                obj.type = OBJ_FLOOR, obj.index = sectorhighlight;

            (capstat) ? pGLShape->Setup(x, y, &obj) : pGLShape->Setup(&obj);
            
            if ((nStat = pGLShape->StatusGet()) >= 0)
            {
                if (nStat == 0)
                    gMapedHud.SetMsgImp(16, "%s Hold LEFT MOUSE and move to draw shape", buffer);
                else if (capstat)
                    gMapedHud.SetMsgImp(16, "%s width: %d, height: %d", buffer, pGLShape->Width(), pGLShape->Height());
                else
                {
                    msg+=sprintf(msg, " Press SPACE to");
                    
                    switch(nStat)
                    {
                        case 1: gMapedHud.SetMsgImp(16, "%s insert loop", buffer);      break;
                        case 2: gMapedHud.SetMsgImp(16, "%s create sector", buffer);    break;
                        case 3: gMapedHud.SetMsgImp(16, "%s split sector(s)", buffer);  break;
                    }
                }
            }
            else if ((msg = retnCodeCheck(nStat, gLoopShapeErrors)) != NULL)
            {
                gMapedHud.SetMsgImp(16, "%s %s", buffer, msg);
            }


            switch(key)
            {
                case KEY_PLUS:
                case KEY_MINUS:
                case KEY_SPACE:
                case KEY_COMMA:
                case KEY_PERIOD:
                    switch(key)
                    {
                        case KEY_SPACE:
                            if (!alt)
                            {
                                if (Beep(nStat > 0))
                                {
                                    pGLShape->Insert(); pGLShape->Reset();
                                    updatesector(posx, posy, &cursectnum);
                                }
                            }
                            break;
                        case KEY_PLUS:
                            pGLShape->AddPoints();
                            break;
                        case KEY_MINUS:
                            pGLShape->RemPoints();
                            break;
                        case KEY_PERIOD:
                            pGLShape->AddAngle();
                            break;
                        case KEY_COMMA:
                            pGLShape->RemAngle();
                            break;

                    }
                    if (key != KEY_SPACE || !alt)
                    {
                        key = 0;
                        BeepOk();
                    }
                    break;
            }

        }
        else if (pGCircleW)
        {
            gMapedHud.SetMsgImp(16, "Press SPACE to insert %d points here", pGCircleW->count);
            pGCircleW->Setup(mousxplc, mousyplc);

            switch(key)
            {
                case KEY_PLUS:
                case KEY_MINUS:
                case KEY_SPACE:
                    switch(key)
                    {
                        case KEY_PLUS:
                        case KEY_MINUS:
                            pGCircleW->SetPoints((key == KEY_PLUS));
                            gMisc.circlePoints = pGCircleW->count;
                            pGCircleW->Setup(mousxplc, mousyplc);
                            break;
                        case KEY_SPACE:
                            scrSetMessage("Circle points inserted");
                            pGCircleW->Insert();
                            DELETE_AND_NULL(pGCircleW);
                            break;
                    }
                    key = 0;
                    BeepOk();
                    break;
            }
        }
        else if (pGDoorSM || pGDoorR || pGDoorZ)
        {
            nThick = (grid <= 0) ? 128 : (2048 >> grid);
            sprintf(buffer, "Door wizard");
            
            if (pGDoorZ)
            {
                nStat = pGDoorZ->StatusGet();
                
                if (linehighlight >= 0)
                {
                    x = mousxplc, y = mousyplc;
                    i = linehighlight;

                    if (!shift)
                        helperDoGridCorrection(&x, &y);

                    getclosestpointonwall(x, y, i, &x, &y);
                    
                    if (!(pGDoorZ->Setup(i, nThick, x, y)))
                    {
                        if ((msg = retnCodeCheck(pGDoorZ->StatusGet(), gDoorWizardErrors)) != NULL)
                            gMapedHud.SetMsgImp(16, "%s error: %s", buffer, msg);
                    }
                    else
                    {
                        sprintf(buffer2, "[Type=%s, Padding=%dpx] - Press SPACE to", gZDoorTypeNames[pGDoorZ->prefs.type], pGDoorZ->info.padding);
                        
                        if (nStat == 4)
                            gMapedHud.SetMsgImp(16, "%s: %s turn this sector into z-motion", buffer, buffer2);
                        else
                            gMapedHud.SetMsgImp(16, "%s: %s insert new door here", buffer, buffer2);
                        
                        switch(key)
                        {
                            case KEY_PLUS:
                            case KEY_MINUS:
                            case KEY_SPACE:
                            case KEY_F2:
                            case KEY_F3:
                                switch(key)
                                {
                                    case KEY_PLUS:  pGDoorZ->SetPadding(+8);                                    break;
                                    case KEY_MINUS: pGDoorZ->SetPadding(-8);                                    break;
                                    case KEY_F2:    pGDoorZ->prefs.type = IncRotate(pGDoorZ->prefs.type, 3);    break;
                                    case KEY_F3:    pGDoorZ->info.center ^= 1;                                  break;
                                    case KEY_SPACE:
                                        if (nStat <= 0
                                            || (nStat == 0x04 && !Confirm("Setup door from the sector?")))
                                                break;
                                        
                                        pGDoorZ->Insert();
                                        DELETE_AND_NULL(pGDoorZ);
                                        asksave = 1;
                                        break;
                                }
                                key = 0;
                                BeepOk();
                                break;
                        }
                    }
                }
                else
                {
                    pGDoorZ->StatusClear(); pGDoorZ->info.canDraw = 0;
                    gMapedHud.SetMsgImp(16, "%s: Hover a wall", buffer);
                }
            }
            else if (pGDoorSM)
            {
                if (linehighlight >= 0)
                {
                    x = mousxplc, y = mousyplc;
                    i = linehighlight;

                    if (!shift)
                        helperDoGridCorrection(&x, &y);

                    getclosestpointonwall(x, y, i, &x, &y);
                    if (!(pGDoorSM->Setup(i, nThick, x, y)))
                    {
                        msg = retnCodeCheck(pGDoorSM->StatusGet(), gDoorWizardErrors);
                        if (msg)
                            gMapedHud.SetMsgImp(16, "%s error: %s", buffer, msg);
                    }
                    else
                    {
                        gMapedHud.SetMsgImp(16, "%s: Press SPACE to insert %s-sided door here", buffer,
                        (pGDoorSM->info.twoSides) ? "DOUBLE" : "ONE");
                    }

                    switch(key)
                    {
                        case KEY_PLUS:
                        case KEY_MINUS:
                        case KEY_SPACE:
                        case KEY_F2:
                            switch(key)
                            {
                                case KEY_PLUS:
                                    pGDoorSM->SetPadding(pGDoorSM->info.padding + 32);
                                    break;
                                case KEY_MINUS:
                                    pGDoorSM->SetPadding(pGDoorSM->info.padding - 32);
                                    break;
                                case KEY_F2:
                                    pGDoorSM->prefs.twoSides^=1;
                                    break;
                                case KEY_SPACE:
                                    if (pGDoorSM->StatusGet() > 0)
                                    {
                                        i = pGDoorSM->info.sector;
                                        sectortype* pSect = &sector[i];
                                        switch(pSect->type)
                                        {
                                            case kSectorSlide:
                                            case kSectorSlideMarked:
                                                if (!Confirm("This sector already a slider. Continue anyway?"))
                                                    break;
                                            default:
                                                pGDoorSM->Insert();
                                                DELETE_AND_NULL(pGDoorSM);
                                                BeepOk();
                                                break;
                                        }
                                    }
                                    break;
                            }
                            key = 0;
                            BeepOk();
                            break;
                    }
                }
                else
                {
                    pGDoorSM->StatusClear();
                    gMapedHud.SetMsgImp(16, "%s: Hover a solid wall", buffer);
                }
            }
            else if (pGDoorR)
            {
                if (linehighlight >= 0)
                {
                    x = mousxplc; y = mousyplc;
                    i = linehighlight;

                    if (!shift)
                        helperDoGridCorrection(&x, &y);

                    getclosestpointonwall(x, y, i, &x, &y);
                    pGDoorR->Setup(i, nThick, x, y);
                    nStat = pGDoorR->StatusGet();

                    if (nStat < 0)
                    {
                        msg = retnCodeCheck(nStat, gDoorWizardErrors);
                        if (msg)
                            gMapedHud.SetMsgImp(16, "%s error: %s", buffer, msg);
                    }
                    else
                    {
                        gMapedHud.SetMsgImp(16, "%s: Press SPACE to insert %s-sided door here", buffer,
                        (pGDoorR->info.twoSides) ? "DOUBLE" : "ONE");
                    }

                    switch(key)
                    {
                        case KEY_F1:
                        case KEY_F2:
                        case KEY_F3:
                        case KEY_F4:
                        case KEY_PLUS:
                        case KEY_MINUS:
                        case KEY_SPACE:
                            switch(key)
                            {
                                case KEY_PLUS:
                                case KEY_MINUS:
                                    if (key == KEY_PLUS)
                                        pGDoorR->info.rotateAngle+=16;
                                    else
                                        pGDoorR->info.rotateAngle-=16;

                                    pGDoorR->info.rotateAngle = ClipRange(pGDoorR->info.rotateAngle, -kAng45, kAng45);
                                    break;
                                case KEY_F2:
                                    pGDoorR->info.twoSides^=1;
                                    break;
                                case KEY_F1:
                                    pGDoorR->info.dir^=1;
                                    break;
                                case KEY_F3:
                                    pGDoorR->info.inside^=1;
                                    break;
                                case KEY_F4:
                                    pGDoorR->info.mode = IncRotate(pGDoorR->info.mode, 3);
                                    break;
                                case KEY_SPACE:
                                {
                                    char a1 = pGDoorR->info.side[0].available;
                                    char a2 = pGDoorR->info.side[1].available;
                                    if (!a1 || (pGDoorR->info.twoSides && !a2))
                                    {
                                        if (!Confirm("One or more doors may be outside the sector.\nInsert anyway?"))
                                            break;
                                    }

                                    pGDoorR->Insert();
                                    DELETE_AND_NULL(pGDoorR);
                                    break;
                                }
                            }
                            key = 0;
                            BeepOk();
                            break;
                    }
                }
                else
                {
                    pGDoorR->StatusClear();
                    gMapedHud.SetMsgImp(16, "%s: Hover a wall", buffer);
                }
            }
        }
        else if (pGArc)
        {
            msg = buffer;
            msg += sprintf(buffer, "Arc wizard");

            if (sectorhighlight >= 0 && hgltCheck(OBJ_SECTOR, sectorhighlight) >= 0)
            {
                pGArc->ClearList();
                pGArc->insertNew = 0;
                for (i = 0; i < highlightsectorcnt; i++)
                    pGArc->slist->Add(highlightsector[i]);
            }
            else
            {
                pGArc->insertNew = 1;
            }

            pGArc->Setup(linehighlight, grid);

            switch(nStat = pGArc->StatusGet())
            {
                case 1:
                    gMapedHud.SetMsgImp(16, "%s: Press SPACE to build arc from %d pieces", buffer, pGArc->NumPieces());
                    break;
                case 2:
                    gMapedHud.SetMsgImp(16, "%s: Press SPACE to build arc from %d sectors", buffer, highlightsectorcnt);
                    break;
                default:
                    if (nStat >= 0 || (msg = retnCodeCheck(nStat, gAutoArcErrors)) == NULL) break;
                    gMapedHud.SetMsgImp(16, "%s error #%d: %s", buffer, klabs(nStat), msg);
                    break;
            }

            switch (key)
            {
                case KEY_SPACE:
                    if (pGArc->StatusGet() > 0)
                    {
                        if (dlgArcWizard(pGArc))
                        {
                            if ((nStat = pGArc->Insert()) < 0
                                && (msg = retnCodeCheck(nStat, gAutoArcErrors)) != NULL)
                                    Alert("Error #%d: %s",  klabs(nStat), msg);

                            updatesector(posx, posy, &cursectnum);
                            DELETE_AND_NULL(pGArc);
                            Beep(nStat > 0);
                        }
                    }
                    key = 0;
                    break;
                case KEY_PLUS:
                case KEY_MINUS:
                    if (pGArc->insertNew)
                    {
                        if (!shift) Beep(pGArc->IterateSideStep(key == KEY_PLUS, grid));
                        else Beep(pGArc->IterateMidStep(key == KEY_PLUS, grid));
                        break;
                    }
                    BeepFail();
                    break;
            }
        }
        else if (pGLoopSplit)
        {
            msg = buffer;
            msg += sprintf(buffer, "Loop Split");

            pGLoopSplit->Setup(linehighlight);
            switch(nStat = pGLoopSplit->StatusGet())
            {
                case 1:
                    gMapedHud.SetMsgImp(16, "%s: Press SPACE to split a sector", buffer);
                    break;
                default:
                    if (nStat >= 0 || (msg = retnCodeCheck(nStat, gLoopSplitErrors)) == NULL) break;
                    gMapedHud.SetMsgImp(16, "%s error #%d: %s", buffer, klabs(nStat), msg);
                    break;
            }

            switch(key)
            {
                case KEY_PLUS:
                case KEY_MINUS:
                    if (!shift) Beep(pGLoopSplit->IterateAngleOffset(key == KEY_PLUS));
                    else Beep(pGLoopSplit->ToggleSkipFlag());
                    break;
                case KEY_SPACE:
                    if (Beep(nStat > 0))
                    {
                        pGLoopSplit->Insert();
                        DELETE_AND_NULL(pGLoopSplit);
                    }
                    key = 0;
                    break;
            }
        }
    }

    pInput = &gEditInput2D[key];

    if (pInput->pFunc)
    {
        r = pInput->pFunc(key, ctrl, shift, alt);

        if (r & PROC_OK)
        {
            switch(r & PROC_UNDO_MASK)
            {
                case PROC_UNDO_CMP: asksave = 1; break;
                case PROC_UNDO_ADD: asksave = 2; break;
            }
        }

        if (r & PROC_BEEP)
            Beep(r & PROC_OK);
    }
    
    if (key)
        keyClear();
}
