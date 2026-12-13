/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Ptolemy Dock: the Mac OS X Dock's behaviour for Mac OS 9, drawn with the Appearance Manager like the rest of
 * Platinum. It is an ordinary application: the Process Manager tells it what runs, the Drag Manager brings files
 * in, and Apple Events ask the Finder to do the rest. No system patches, no forced activation.
 */
#include "classic.h"
#include <Gestalt.h>

enum {
    kMaxTiles = 48,       /* kept and running tiles together */
    kDockHeight = 46,
    kPad = 4,             /* space at either end of the Dock */
    kSeparatorWidth = 12, /* between the applications and everything else */
    kSlotWidth = 40,      /* a tile's width until the Dock has to shrink */
    kMaxDrops = 16,       /* files taken from one drag */
    kMaxMenuItems = 40    /* items listed in a folder's menu */
};
enum { kindApp = 1, kindFolder, kindDocument, kindDisk, kindFinder, kindTrash };
enum { kARMNoUI = 2, kARMSearch = 0x100 };   /* Alias Manager rules; Multiversal lacks the names */

typedef ProcessSerialNumber PSN;
typedef struct OpaqueIconRef *IconRef;
OSErr GetFrontProcess(PSN *);   /* InterfaceLib; Multiversal declares it only for Executor */

typedef struct {
    FSSpec file;
    PSN psn;        /* zero unless the application runs */
    IconRef icon;
    int kind;
} Tile;

static Tile kept[kMaxTiles];    /* the kept tiles as saved, applications first */
static Tile tiles[kMaxTiles];   /* what the Dock shows */
static Tile fresh[kMaxTiles];   /* the next 'tiles', built by refreshTiles */
static int keptCount, keptApps, tileCount, firstRight, slotWidth = kSlotWidth, dockWidth, dockTop;
static int namedTile = -1, pressedTile = -1, dropTile = -1, gapX = -1, movingTile = -1;
static int autoHide, visible, fullScreen, pointerNear, layoutDirty = 1, raised, trashFull = -1;
static int droppedCount, haveTrash, havePrefs, startupAsked;
static long trashDirID;
static PSN self, finder, previous;
static FSSpec finderFile, trashFolder, prefsFile, launchedApp, droppedFiles[kMaxDrops];
static Point dropPoint;
static uint32_t launchedAt;
static Rect screen;

/* CarbonLib calls that Multiversal does not declare (Mac OS 9.2.2 always has CarbonLib) */
OSStatus CreateNewWindow(UInt32, UInt32, const Rect *, WindowRef *);
OSErr GetIconRefFromFile(const FSSpec *, IconRef *, SInt16 *);
OSErr GetIconRef(SInt16, OSType, OSType, IconRef *);
OSErr PlotIconRef(const Rect *, SInt16, SInt16, UInt32, IconRef);
OSErr ReleaseIconRef(IconRef);
OSErr ShowHideProcess(const PSN *, Boolean);
Boolean IsMenuBarVisible(void);
OSStatus SetThemeBackground(SInt16, SInt16, Boolean);
OSStatus DrawThemeSeparator(const Rect *, UInt32);
OSErr SetMenuItemIconHandle(MenuHandle, SInt16, UInt8, Handle);
SInt16 GetMenuHeight(MenuHandle);
SInt16 GetMenuID(MenuHandle);
void GetGlobalMouse(Point *);

static int samePSN(PSN a, PSN b)
{
    return a.lowLongOfPSN == b.lowLongOfPSN && a.highLongOfPSN == b.highLongOfPSN;
}

static int isRunning(PSN p)
{
    return p.highLongOfPSN || p.lowLongOfPSN;
}

static int sameFile(const FSSpec *a, const FSSpec *b)
{
    return a->vRefNum == b->vRefNum && a->parID == b->parID && !memcmp(a->name, b->name, 1 + a->name[0]);
}

static int dockLeftEdge(void)
{
    return (screen.left + screen.right - dockWidth) / 2;
}

/* What kind of tile a file makes; an alias is resolved in place. 0: it is gone, or it is the Dock itself. */
static int kindOf(FSSpec *f)
{
    Boolean isFolder, wasAlias;
    FInfo info;

    if (ResolveAliasFile(f, 1, &isFolder, &wasAlias))
        return 0;
    if (isFolder)
        return f->parID == 1 ? kindDisk : kindFolder;
    if (FSpGetFInfo(f, &info) || info.fdCreator == 'PtDk')
        return 0;
    return info.fdType == 'APPL' ? kindApp : kindDocument;
}

static int keptIndex(const FSSpec *f)
{
    for (int i = 0; i < keptCount; i++)
        if (sameFile(&kept[i].file, f))
            return i;
    return -1;
}

static void removeKept(int i)
{
    if (i < keptApps)
        keptApps--;
    keptCount--;
    memmove(kept + i, kept + i + 1, (keptCount - i) * sizeof(Tile));
    layoutDirty = 1;
}

/* Keep a tile at position 'at' of its part: applications left of the separator, the rest right of it.
 * at < 0: at the end. */
static void keepAt(const FSSpec *f, int kind, int at)
{
    int i = keptIndex(f);

    if (i >= 0) {   /* a move: the old place no longer counts */
        if (at > (i < keptApps ? i : i - keptApps))
            at--;
        removeKept(i);
    }
    if (keptCount == kMaxTiles)
        return;

    int isApp = kind == kindApp, base = isApp ? 0 : keptApps, n = isApp ? keptApps : keptCount - keptApps;
    if (at < 0 || at > n)
        at = n;
    memmove(kept + base + at + 1, kept + base + at, (keptCount - base - at) * sizeof(Tile));
    kept[base + at] = (Tile){ .file = *f, .kind = kind };
    keptCount++;
    keptApps += isApp;
    layoutDirty = 1;
}

/* Preferences live in System Folder:Preferences:Ptolemy Dock Preferences: one 'alis' resource per kept tile,
 * from ID 128 in Dock order, and 'PtDk' 128 with the settings (version 1, hiding on or off, Open at Startup offered). */
static void savePrefs(void)
{
    short previousFile = CurResFile(), ref;
    Handle h;

    if (!havePrefs)
        return;
    FSpCreateResFile(&prefsFile, 'PtDk', 'pref', 0);
    if ((ref = FSpOpenResFile(&prefsFile, fsRdWrPerm)) == -1)
        return;
    UseResFile(ref);

    for (short n = Count1Resources('alis'); n > 0; n--) {
        if (!(h = Get1IndResource('alis', 1)))
            break;
        RemoveResource(h);
        if (ResError())
            break;
        DisposeHandle(h);
    }
    if ((h = Get1Resource('PtDk', 128))) {
        RemoveResource(h);
        if (!ResError())
            DisposeHandle(h);
    }

    for (int i = 0; i < keptCount; i++) {
        AliasHandle alias = NULL;
        if (!NewAlias(NULL, &kept[i].file, &alias))
            AddResource((Handle)alias, 'alis', 128 + i, (ConstStringPtr)"");
    }
    if ((h = NewHandleClear(4))) {
        (*h)[0] = 1;
        (*h)[1] = autoHide;
        (*h)[2] = startupAsked;
        AddResource(h, 'PtDk', 128, (ConstStringPtr)"");
    }
    UpdateResFile(ref);
    CloseResFile(ref);
    UseResFile(previousFile);
}

/* An application by its creator, through each volume's Desktop Database, as the Finder finds them */
static int findApp(OSType creator, FSSpec *f)
{
    for (short i = 1;; i++) {
        HParamBlockRec volume = { 0 };
        DTPBRec desktop = { 0 };
        Str255 name;

        volume.volumeParam.ioVolIndex = i;
        if (PBHGetVInfoSync(&volume))
            return 0;
        desktop.ioVRefNum = volume.volumeParam.ioVRefNum;
        if (PBDTGetPath(&desktop))
            continue;
        desktop.ioNamePtr = name;
        desktop.ioIndex = 0;
        desktop.ioFileCreator = creator;
        if (!PBDTGetAPPLSync(&desktop) && !FSMakeFSSpec(volume.volumeParam.ioVRefNum, desktop.ioAPPLParID, name, f))
            return 1;
    }
}

static int findSystemFolder(OSType type, FSSpec *f)
{
    short vRefNum;
    long dirID;

    return !FindFolder(-32768, type, 0, &vRefNum, &dirID) && !FSMakeFSSpec(vRefNum, dirID, (ConstStringPtr)"", f);
}

/* The first start: the system's own applications, the way Mac OS X fills its Dock */
static void addDefaultTiles(void)
{
    /* Outlook Express, Internet Explorer, QuickTime Player, Sherlock 2, SimpleText */
    static const OSType creators[] = { 'MSNM', 'MSIE', 'TVOD', 'fndf', 'ttxt', 0 };
    FSSpec f;
    Str255 name;
    short vRefNum;
    long dirID;

    for (int i = 0; creators[i]; i++)
        if (findApp(creators[i], &f))
            keepAt(&f, kindApp, -1);
    pas(name, "Applications (Mac OS 9)");   /* a Mac OS X disk has its own Applications folder */
    if (findSystemFolder('apps', &f) ||
        (!FindFolder(-32768, 'macs', 0, &vRefNum, &dirID) && !FSMakeFSSpec(vRefNum, 2, name, &f)))
        keepAt(&f, kindFolder, -1);
    if (findSystemFolder('ctrl', &f))
        keepAt(&f, kindFolder, -1);
}

static void loadPrefs(void)
{
    short vRefNum, ref, previousFile = CurResFile();
    long dirID;
    Str255 name;
    Handle settings = NULL;

    if (FindFolder(-32768, 'pref', 1, &vRefNum, &dirID))
        return;
    pas(name, "Ptolemy Dock Preferences");
    OSErr err = FSMakeFSSpec(vRefNum, dirID, name, &prefsFile);
    if (err && err != fnfErr)
        return;
    havePrefs = 1;

    if (!err && (ref = FSpOpenResFile(&prefsFile, fsRdPerm)) != -1) {
        UseResFile(ref);
        if ((settings = Get1Resource('PtDk', 128)) && GetHandleSize(settings) >= 3) {
            autoHide = (*settings)[1] != 0;
            startupAsked = (*settings)[2] != 0;
        }
        for (short id = 128; id < 128 + kMaxTiles; id++) {
            Handle alias = Get1Resource('alis', id);
            FSSpec f;
            short found = 1;
            Boolean wasChanged;
            int kind;
            if (alias &&
                !MatchAlias(NULL, kARMNoUI | kARMSearch, (AliasHandle)alias, &found, (FSSpecArrayPtr)&f, &wasChanged,
                            NULL, NULL) &&
                found == 1 && (kind = kindOf(&f)))
                keepAt(&f, kind, -1);
        }
        CloseResFile(ref);
        UseResFile(previousFile);
    }
    if (!settings) {
        addDefaultTiles();
        savePrefs();
    }
}

static void releaseTileIcons(void)
{
    for (int i = 0; i < tileCount; i++)
        if (tiles[i].icon)
            ReleaseIconRef(tiles[i].icon);
}

static int trashItemCount(void)
{
    CInfoPBRec pb = { 0 };
    Str255 name = { 0 };

    pb.dirInfo.ioNamePtr = name;
    pb.dirInfo.ioVRefNum = trashFolder.vRefNum;
    pb.dirInfo.ioFDirIndex = -1;
    pb.dirInfo.ioDrDirID = trashDirID;
    return haveTrash && !PBGetCatInfoSync(&pb) ? pb.dirInfo.ioDrNmFls : 0;
}

/* The Finder, the kept applications, the other running applications | kept folders and documents, the Trash.
 * Returns 1 when that changed and the icons were fetched again. */
static int refreshTiles(void)
{
    int n = 1, firstRunning, right, full;
    PSN psn = { 0, 0 };

    for (int i = 0; i < keptApps; i++)
        fresh[n++] = kept[i];
    firstRunning = n;
    finder = (PSN){ 0, 0 };

    while (!GetNextProcess(&psn)) {
        FSSpec file = { 0 };
        Str255 name;
        ProcessInfoRec info = { 0 };
        int k = -1;

        info.processInfoLength = sizeof info;
        info.processAppSpec = &file;
        info.processName = name;
        if (samePSN(psn, self) || GetProcessInformation(&psn, &info) ||
            (info.processMode & (modeOnlyBackground | modeDeskAccessory)) || !file.name[0])
            continue;
        if (info.processSignature == 'MACS') {
            finder = psn;
            finderFile = file;
            continue;
        }
        for (int i = 1; i < firstRunning; i++)
            if (sameFile(&fresh[i].file, &file))
                k = i;
        if (k < 0) {   /* running but not kept: it joins the applications until it quits */
            if (n >= kMaxTiles - 1 - (keptCount - keptApps))
                continue;
            fresh[k = n++] = (Tile){ .file = file, .kind = kindApp };
        }
        fresh[k].psn = psn;
    }
    fresh[0] = (Tile){ .file = finderFile, .psn = finder, .kind = kindFinder };
    right = n;
    for (int i = keptApps; i < keptCount; i++)
        fresh[n++] = kept[i];
    fresh[n++] = (Tile){ .file = trashFolder, .kind = kindTrash };
    full = trashItemCount() > 0;

    int differs = layoutDirty || n != tileCount || right != firstRight || full != trashFull;
    for (int i = 0; i < n && !differs; i++)
        differs = !sameFile(&tiles[i].file, &fresh[i].file) || !samePSN(tiles[i].psn, fresh[i].psn);
    if (!differs)
        return 0;

    releaseTileIcons();
    memcpy(tiles, fresh, n * sizeof(Tile));
    tileCount = n;
    firstRight = right;
    trashFull = full;
    layoutDirty = 0;
    for (int i = 0; i < n; i++) {
        SInt16 label;
        IconRef *icon = &tiles[i].icon;
        *icon = NULL;
        if (tiles[i].kind == kindTrash) {
            if (GetIconRef(-32768, 'macs', full ? 'ftrh' : 'trsh', icon))
                *icon = NULL;
        } else if (tiles[i].file.name[0] && GetIconRefFromFile(&tiles[i].file, icon, &label))
            *icon = NULL;
    }
    return 1;
}

/*
 * The Control Strip, expanded along the bottom of the screen, has black top and bottom edges 24 rows apart;
 * collapsed, only its tab stays. A Carbon application cannot learn this otherwise: FindWindow sees no window
 * there, and SBIsControlStripVisible once answered "hidden" for a strip on screen and calls a collapsed one
 * visible. So the Dock reads those two rows, a few hundred pixels twice a second, and moves up only when the
 * strip actually reaches it.
 */
static int isDarkPixel(PixMapHandle pixMap, int x, int y)
{
    PixMapPtr p = *pixMap;
    unsigned char *row = (unsigned char *)p->baseAddr + (long)(y - p->bounds.top) * (p->rowBytes & 0x3fff);

    x -= p->bounds.left;
    if (p->pixelSize == 32) {
        uint32_t v = ((uint32_t *)row)[x];
        return (v >> 16 & 255) < 48 && (v >> 8 & 255) < 48 && (v & 255) < 48;
    }
    if (p->pixelSize == 16) {
        uint16_t v = ((uint16_t *)row)[x];
        return (v >> 10 & 31) < 6 && (v >> 5 & 31) < 6 && (v & 31) < 6;
    }
    return p->pixelSize == 8 && row[x] == 255;
}

/* 1 when an expanded Control Strip along the bottom reaches into left...right */
static int controlStripReaches(int left, int right)
{
    long response = 0;
    PixMapHandle pixMap = (**GetMainDevice()).gdPMap;
    int topEdge = screen.bottom - 24, bottomEdge = screen.bottom - 1, x;

    if (Gestalt('sdev', &response) || !(response & 1) || !pixMap)
        return 0;
    for (x = screen.left + 20; x < screen.right - 20 && isDarkPixel(pixMap, x, topEdge) &&
                               isDarkPixel(pixMap, x, bottomEdge); x++)
        ;   /* from the left edge of the screen */
    if (x - screen.left >= 140 && x >= left - 4)
        return 1;
    for (x = screen.right - 21; x > screen.left + 20 && isDarkPixel(pixMap, x, topEdge) &&
                                isDarkPixel(pixMap, x, bottomEdge); x--)
        ;   /* or from the right edge */
    return screen.right - x >= 140 && x <= right + 4;
}

/* Centred on the bottom edge; the tiles shrink to fit, as on Mac OS X */
static void layoutDock(void)
{
    int room = screen.right - screen.left - 16;

    slotWidth = kSlotWidth;
    while (slotWidth > 24 && 2 * kPad + kSeparatorWidth + tileCount * slotWidth > room)
        slotWidth -= 4;
    dockWidth = 2 * kPad + kSeparatorWidth + tileCount * slotWidth;
    dockTop = screen.bottom - kDockHeight - (raised ? 28 : 2);
    MoveWindow(window, dockLeftEdge(), dockTop, 0);
    SizeWindow(window, dockWidth, kDockHeight, 1);
}

static int slotX(int i)
{
    return kPad + i * slotWidth + (i >= firstRight ? kSeparatorWidth : 0);
}

static void iconRect(int i, Rect *r)
{
    int size = slotWidth - 8, x = slotX(i) + 4;
    SetRect(r, x, 37 - size, x + size, 37);
}

/* The tile under a point of the Dock window; -2: the separator, -1: nothing */
static int tileAt(Point p)
{
    if (p.v < 0 || p.v >= kDockHeight || p.h < kPad || p.h >= dockWidth - kPad)
        return -1;
    int u = p.h - kPad;
    if (u < firstRight * slotWidth)
        return u / slotWidth;
    if ((u -= firstRight * slotWidth) < kSeparatorWidth)
        return -2;
    u = firstRight + (u - kSeparatorWidth) / slotWidth;
    return u < tileCount ? u : -1;
}

/* An open application, marked as Mac OS X 10.0 did; grey while it is still launching */
static void drawRunningMark(int x, int y, int launching)
{
    ink(launching ? 0x888888 : 0x000000);
    for (int k = 0; k < 4; k++) {
        MoveTo(x - k, y + k);
        LineTo(x + k, y + k);
    }
}

/*
 * Hidden in the About item, the way Mac OS hid its credits: hold Option while choosing it, and the Finder's own
 * face - the Happy Finder - takes over the Dock for three seconds to say what every Macintosh said at startup.
 */
static uint32_t helloUntil;

static int optionHeld(void)
{
    uint8_t keys[16];

    GetKeys(keys);
    return keys[0x3a >> 3] >> (0x3a & 7) & 1;   /* 0x3a: the Option key */
}

static void drawHello(void)
{
    Rect face;
    Str255 words;

    SetRect(&face, kPad + 4, 5, kPad + 36, 37);
    if (tiles[0].icon)   /* the first tile is always the Finder */
        PlotIconRef(&face, 5, 0, 0, tiles[0].icon);
    pas(words, "Welcome to Macintosh.");
    ink(0x000000);
    TextFont(0);
    TextSize(12);
    MoveTo(kPad + 46, 26);
    DrawString(words);
}

static void drawDock(void)
{
    Rect all = { 0, 0, kDockHeight, dockWidth }, line;
    int separatorX = kPad + firstRight * slotWidth + kSeparatorWidth / 2 - 1;
    uint32_t now = TickCount();

    if (!visible)
        return;
    SetPortWindowPort(window);
    SetThemeBackground(7, 32, 1);   /* kThemeBrushUtilityWindowBackgroundActive */
    EraseRect(&all);
    bar(0, 0, dockWidth, 1, 0xffffff);
    bar(0, 0, 1, kDockHeight, 0xffffff);
    bar(0, kDockHeight - 1, dockWidth, 1, 0x999999);
    bar(dockWidth - 1, 0, 1, kDockHeight, 0x999999);
    if (now < helloUntil) {
        drawHello();
        return;
    }
    SetRect(&line, separatorX, 6, separatorX + 2, kDockHeight - 6);
    DrawThemeSeparator(&line, 1);

    for (int i = 0; i < tileCount; i++) {
        Rect r;
        iconRect(i, &r);
        int dark = i == pressedTile || i == dropTile || (i == movingTile && gapX >= 0);
        int launching = tiles[i].kind == kindApp && !isRunning(tiles[i].psn) && sameFile(&tiles[i].file, &launchedApp) &&
                        now - launchedAt < 600;
        /* transform 1 dims a tile dragged away, 0x4000 darkens it as selected */
        if (!tiles[i].icon ||
            PlotIconRef(&r, 5, i == movingTile && gapX < 0 ? 1 : dark ? 0x4000 : 0, 0, tiles[i].icon)) {
            ink(dark ? 0x555555 : 0x888888);   /* no icon: a rounded square with the first letter */
            PaintRoundRect(&r, 8, 8);
            ink(0xffffff);
            TextFont(0);
            TextSize(12);
            MoveTo((r.left + r.right) / 2 - 4, (r.top + r.bottom) / 2 + 5);
            DrawChar(tiles[i].kind == kindTrash ? 'T' : tiles[i].file.name[0] ? tiles[i].file.name[1] : 'F');
        }
        if (isRunning(tiles[i].psn) || launching)
            drawRunningMark((r.left + r.right) / 2, 39, launching);
    }
    if (gapX >= 0)
        bar(gapX - 1, 4, 2, 34, 0x000000);
    ink(0x000000);
}

/* The palette's title names the tile under the pointer, the way Mac OS X labels them */
static void showTileName(int i)
{
    Str255 title;

    if (i >= 0 && pressedTile < 0) {
        if (tiles[i].kind == kindTrash)
            pas(title, "Trash");
        else
            memcpy(title, tiles[i].file.name, 1 + tiles[i].file.name[0]);
    } else
        title[0] = 0;
    SetWTitle(window, title);
}

static void showDock(void)
{
    if (!visible && !fullScreen) {
        visible = 1;
        ShowWindow(window);
        drawDock();
    }
}

static void hideDock(void)
{
    if (visible) {
        visible = 0;
        HideWindow(window);
    }
}

static int bringToFront(PSN *p)
{
    return isRunning(*p) && !SetFrontProcess(p);
}

/* The Dock keeps no focus: whatever was in front before the click comes back */
static void returnFocus(void)
{
    PSN front;

    if (GetFrontProcess(&front) || !samePSN(front, self))
        return;
    if (!bringToFront(&previous))
        bringToFront(&finder);
}

/* Apple Events, built the way the Finder sends them: files as aliases */
static OSErr putFiles(AppleEvent *ev, AEKeyword key, const FSSpec *f, int n, int asList)
{
    AEDescList files = { 0 };
    OSErr err = asList ? AECreateList(NULL, 0, 0, &files) : 0;

    for (int i = 0; i < n && !err; i++) {
        AliasHandle alias = NULL;
        if ((err = NewAlias(NULL, (FSSpec *)&f[i], &alias)))
            break;
        HLock((Handle)alias);
        err = asList ? AEPutPtr(&files, 0, 'alis', *alias, GetHandleSize((Handle)alias))
                     : AEPutParamPtr(ev, key, 'alis', *alias, GetHandleSize((Handle)alias));
        DisposeHandle((Handle)alias);
    }
    if (asList && !err)
        err = AEPutParamDesc(ev, key, &files);
    AEDisposeDesc(&files);
    return err;
}

/* An event to a running application, or to the Finder by its signature when 'to' is zero */
static OSErr sendEvent(const PSN *to, OSType eventClass, OSType eventID, const FSSpec *f, int n, const FSSpec *dest)
{
    AEAddressDesc address = { 0 };
    AppleEvent ev = { 0 }, reply = { 0 };
    OSType signature = 'MACS';
    OSErr err = isRunning(*to) ? AECreateDesc('psn ', to, sizeof(PSN), &address)
                               : AECreateDesc('sign', &signature, 4, &address);

    if (!err)
        err = AECreateAppleEvent(eventClass, eventID, &address, -1, 0, &ev);
    if (!err && n)
        err = putFiles(&ev, '----', f, n, 1);
    if (!err && dest)
        err = putFiles(&ev, 'insh', dest, 1, 0);
    if (!err)
        err = AESend(&ev, &reply, kAENoReply | kAECanInteract, 0, -1, NULL, NULL);
    AEDisposeDesc(&ev);
    AEDisposeDesc(&address);
    AEDisposeDesc(&reply);
    return err;
}

/* Launches an application in front, with documents to open when there are any */
static OSErr launchApp(const FSSpec *file, const FSSpec *docs, int n)
{
    LaunchParamBlockRec pb = { 0 };
    AppleEvent ev = { 0 };
    AEAddressDesc address = { 0 };
    AEDesc parameters = { 0 };
    FInfo info;
    OSErr err = 0;

    pb.launchBlockID = extendedBlock;
    pb.launchEPBLength = extendedBlockLen;
    pb.launchControlFlags = launchContinue | 0x0800;   /* launchNoFileFlags */
    pb.launchAppSpec = (FSSpecPtr)file;
    if (n) {
        if (!(err = FSpGetFInfo((FSSpec *)file, &info)))
            err = AECreateDesc('sign', &info.fdCreator, 4, &address);
        if (!err)
            err = AECreateAppleEvent('aevt', 'odoc', &address, -1, 0, &ev);
        if (!err)
            err = putFiles(&ev, '----', docs, n, 1);
        if (!err)
            err = AECoerceDesc(&ev, 'appa', &parameters);
        if (!err) {
            HLock(parameters.dataHandle);
            pb.launchAppParameters = (AppParametersPtr)*parameters.dataHandle;
        }
    }
    if (!err)
        err = LaunchApplication(&pb);
    if (parameters.dataHandle)
        HUnlock(parameters.dataHandle);
    AEDisposeDesc(&parameters);
    AEDisposeDesc(&ev);
    AEDisposeDesc(&address);
    if (!err) {
        launchedApp = *file;
        launchedAt = TickCount();
    }
    return err;
}

/* A document, folder or disk opens through the Finder; an application starts directly */
static int openItem(const FSSpec *f)
{
    FSSpec resolved = *f;
    int kind = kindOf(&resolved);

    if (kind == kindApp)
        return !launchApp(&resolved, NULL, 0);
    return kind && !sendEvent(&finder, 'aevt', 'odoc', f, 1, NULL) && bringToFront(&finder);
}

/* A click on a tile. Option hides the other applications, as in the Finder. 1: another application came forward. */
static int openTile(int i, unsigned modifiers)
{
    Tile *t = tiles + i;

    if (t->kind == kindApp && isRunning(t->psn)) {
        if (!bringToFront(&t->psn))
            return 0;
        if (modifiers & optionKey)
            for (int j = 0; j < tileCount; j++)
                if (j != i && isRunning(tiles[j].psn))
                    ShowHideProcess(&tiles[j].psn, 0);
        return 1;
    }
    if (t->kind == kindApp      ? !launchApp(&t->file, NULL, 0)
        : t->kind == kindFinder ? bringToFront(&finder)
                                : openItem(t->kind == kindTrash ? &trashFolder : &t->file)) {
        drawDock();
        return 1;
    }
    SysBeep(1);
    return 0;
}

/* Menus open upwards from the tile, as on Mac OS X */
static int popUpAbove(MenuHandle menu, int x)
{
    InsertMenu(menu, -1);
    CalcMenuSize(menu);
    long choice = PopUpMenuSelect(menu, dockTop - GetMenuHeight(menu) - 3, x, 1);
    DeleteMenu(GetMenuID(menu));
    return choice & 65535;
}

/* A folder's visible items, with their icons, at the top of its tile's menu */
static int addFolderItems(MenuHandle menu, const FSSpec *dir, FSSpec *items, IconRef *icons)
{
    CInfoPBRec pb = { 0 };
    Str255 name, placeholder;
    long dirID;
    int n = 0;
    SInt16 label;

    memcpy(name, dir->name, 1 + dir->name[0]);
    pas(placeholder, "x");   /* AppendMenu would read metacharacters in a file name; SetMenuItemText does not */
    pb.dirInfo.ioNamePtr = name;
    pb.dirInfo.ioVRefNum = dir->vRefNum;
    pb.dirInfo.ioDrDirID = dir->parID;
    if (PBGetCatInfoSync(&pb))
        return 0;
    dirID = pb.dirInfo.ioDrDirID;

    for (short k = 1; n < kMaxMenuItems; k++) {
        CInfoPBRec item = { 0 };
        item.hFileInfo.ioNamePtr = name;
        item.hFileInfo.ioVRefNum = dir->vRefNum;
        item.hFileInfo.ioDirID = dirID;
        item.hFileInfo.ioFDirIndex = k;
        if (PBGetCatInfoSync(&item))
            break;
        /* kIsInvisible, in the folder's or the file's Finder flags */
        if (((item.hFileInfo.ioFlAttrib & 16) ? item.dirInfo.ioDrUsrWds.frFlags
                                               : item.hFileInfo.ioFlFndrInfo.fdFlags) & 0x4000)
            continue;
        if (FSMakeFSSpec(dir->vRefNum, dirID, name, &items[n]))
            continue;
        AppendMenu(menu, placeholder);
        SetMenuItemText(menu, n + 1, name);
        icons[n] = NULL;
        if (!GetIconRefFromFile(&items[n], &icons[n], &label))
            SetMenuItemIconHandle(menu, n + 1, 6, (Handle)icons[n]);   /* kMenuIconRefType */
        n++;
    }
    return n;
}

/* A tile's menu, on Control-click or a long press. 1: another application came forward. */
static int tileMenu(int i)
{
    enum { Open = 1, Show, Keep, Remove, Hide, Quit, Empty };
    static FSSpec items[kMaxMenuItems];
    IconRef icons[kMaxMenuItems];
    Tile t = tiles[i];
    int action[64], n = 0, folderItems = 0, result = 0, choice, isKept = keptIndex(&t.file) >= 0;
    Str255 text;
    Rect box;

    pas(text, "Dock");
    MenuHandle menu = NewMenu(200, text);
    if (!menu)
        return 0;
#define ADD(label, code)              \
    do {                              \
        pas(text, label);             \
        AppendMenu(menu, text);       \
        action[++n] = code;           \
    } while (0)
    if (t.kind == kindFolder || t.kind == kindDisk)
        n = folderItems = addFolderItems(menu, &t.file, items, icons);
    if (folderItems)
        ADD("(-", 0);
    if (t.kind == kindTrash) {
        ADD("Open", Open);
        ADD("Empty Trash", Empty);
    } else if (t.kind == kindFinder)
        ADD("Hide", Hide);
    else {
        if (t.kind != kindApp || !isRunning(t.psn))
            ADD("Open", Open);
        ADD("Show in Finder", Show);
        if (isKept)
            ADD("Remove from Dock", Remove);
        else
            ADD("Keep in Dock", Keep);
        if (t.kind == kindApp && isRunning(t.psn)) {
            ADD("(-", 0);
            ADD("Hide", Hide);
            ADD("Quit", Quit);
        }
    }
#undef ADD
    iconRect(i, &box);
    pressedTile = i;
    drawDock();
    choice = n ? popUpAbove(menu, dockLeftEdge() + box.left) : 0;
    pressedTile = -1;
    drawDock();
    DisposeMenu(menu);
    if (choice > 0 && choice <= folderItems)
        result = openItem(&items[choice - 1]);
    for (int j = 0; j < folderItems; j++)
        if (icons[j])
            ReleaseIconRef(icons[j]);

    switch (choice > folderItems && choice <= n ? action[choice] : 0) {
    case Open:
        result = openTile(i, 0);
        break;
    case Show:
        result = !sendEvent(&finder, 'misc', 'mvis', &t.file, 1, NULL) && bringToFront(&finder);
        break;
    case Keep:
        keepAt(&t.file, t.kind, -1);
        savePrefs();
        break;
    case Remove:
        removeKept(keptIndex(&t.file));
        savePrefs();
        break;
    case Hide:
        ShowHideProcess(t.kind == kindFinder ? &finder : &t.psn, 0);
        break;
    case Quit:
        if (sendEvent(&t.psn, 'aevt', 'quit', NULL, 0, NULL))
            SysBeep(1);
        break;
    case Empty:
        result = !sendEvent(&finder, 'fndr', 'empt', NULL, 0, NULL) && bringToFront(&finder);
        break;
    }
    return result;
}

/* Open at Startup: an alias of the Dock in System Folder:Startup Items, as the Finder makes one. 2: it is there,
 * 1: it is not, 0: it cannot be - no Startup Items folder, or the Dock runs from a locked disk (a CD), whose alias
 * would greet every start with "the original item could not be found". */
static int startupItem(FSSpec *alias, FSSpec *app)
{
    ProcessInfoRec info = { 0 };
    HParamBlockRec volume = { 0 };
    short vRefNum;
    long dirID;
    Str255 name;

    info.processInfoLength = sizeof info;
    info.processAppSpec = app;
    if (GetProcessInformation(&self, &info) || FindFolder(-32768, 'strt', 1, &vRefNum, &dirID))
        return 0;
    volume.volumeParam.ioVRefNum = app->vRefNum;
    if (PBHGetVInfoSync(&volume) || (volume.volumeParam.ioVAtrb & 0x8080))   /* software or hardware lock */
        return 0;
    pas(name, "Ptolemy Dock");
    OSErr err = FSMakeFSSpec(vRefNum, dirID, name, alias);
    return !err ? 2 : err == fnfErr ? 1 : 0;
}

static void setStartup(int on)
{
    FSSpec alias, app;
    AliasHandle h = NULL;
    FInfo info;
    int state = startupItem(&alias, &app);
    short previousFile = CurResFile(), ref;

    if (!state || (state == 2) == on)
        return;
    if (!on) {
        FSpDelete(&alias);
        return;
    }
    if (NewAlias(NULL, &app, &h))
        return;
    FSpCreateResFile(&alias, 'PtDk', 'adrp', 0);   /* an alias of an application: 'adrp' and its creator */
    if ((ref = FSpOpenResFile(&alias, fsRdWrPerm)) == -1) {
        DisposeHandle((Handle)h);
        FSpDelete(&alias);
        return;
    }
    UseResFile(ref);
    AddResource((Handle)h, 'alis', 0, (ConstStringPtr)"");
    OSErr err = ResError();
    CloseResFile(ref);
    UseResFile(previousFile);
    if (err || FSpGetFInfo(&alias, &info)) {
        FSpDelete(&alias);
        return;
    }
    info.fdFlags |= 0x8000;   /* kIsAlias */
    FSpSetFInfo(&alias, &info);
}

/* The separator's menu: the Dock's own settings */
static void dockMenu(Point where)
{
    Str255 text;

    pas(text, "Dock");
    MenuHandle menu = NewMenu(201, text);
    if (!menu)
        return;
    FSSpec alias, app;
    int startup = startupItem(&alias, &app);
    pas(text, autoHide ? "Turn Hiding Off;Open at Startup;(-;About Ptolemy Dock\xc9;Quit Dock"
                       : "Turn Hiding On;Open at Startup;(-;About Ptolemy Dock\xc9;Quit Dock");
    AppendMenu(menu, text);
    CheckMenuItem(menu, 2, startup == 2);
    if (!startup)
        DisableMenuItem(menu, 2);
    int choice = popUpAbove(menu, where.h - 12);
    DisposeMenu(menu);

    if (choice == 1) {
        autoHide = !autoHide;
        savePrefs();
        if (!autoHide)
            showDock();
    }
    if (choice == 2)
        setStartup(startup != 2);
    if (choice == 4 && optionHeld()) {
        helloUntil = TickCount() + 180;
        drawDock();
    } else if (choice == 4) {   /* a modal alert needs the Dock in front, or it waits unseen behind the front app */
        PSN front;
        EventRecord e;
        SetFrontProcess(&self);
        for (int n = 0; n < 30 && (GetFrontProcess(&front) || !samePSN(front, self)); n++)
            WaitNextEvent(0, &e, 2, NULL);
        about();
        returnFocus();
    }
    if (choice == 5)
        done = 1;
}

/* Dragging: a tile moves within the Dock or leaves it; files dropped from the Finder join it or go to a tile */

/* Where a tile of this kind would go for a pointer at x: the index in its part, and the gap's x for the line */
static int insertionIndex(int kind, int x, int *lineX)
{
    if (kind == kindApp) {
        int slot = (x - kPad + slotWidth / 2) / slotWidth;
        if (slot < 1)
            slot = 1;   /* never before the Finder */
        if (slot > 1 + keptApps)
            slot = 1 + keptApps;
        *lineX = kPad + slot * slotWidth;
        return slot - 1;
    }
    int from = kPad + firstRight * slotWidth + kSeparatorWidth, n = keptCount - keptApps,
        slot = x < from ? 0 : (x - from + slotWidth / 2) / slotWidth;
    if (slot > n)
        slot = n;
    *lineX = from + slot * slotWidth;
    return slot;
}

static int tileAccepts(int i, int kind)
{
    int k = tiles[i].kind;
    return k == kindTrash || k == kindFolder || k == kindDisk || ((k == kindApp || k == kindFinder) && kind != kindApp);
}

static int overIcon(int i, Point p)
{
    Rect r;
    iconRect(i, &r);
    InsetRect(&r, -3, -3);
    return PtInRect(p, &r);
}

/* The tile darkens while it moves and dims once it is away from the Dock; letting go away removes it */
static void moveTile(int i)
{
    Tile t = tiles[i];
    Point global, p;
    int lineX = -1, away = 0;

    if (t.kind == kindFinder || t.kind == kindTrash)
        return;
    SetPortWindowPort(window);
    movingTile = i;
    do {   /* our own loop: DragGrayRgn does not track for an application in the background */
        int at = -1, out;
        GetGlobalMouse(&global);
        p = global;
        GlobalToLocal(&p);
        out = p.v < -24 || p.v > kDockHeight + 24 || p.h < -24 || p.h > dockWidth + 24;
        if (!out)
            insertionIndex(t.kind, p.h, &at);
        if (at != gapX || out != away) {
            gapX = at;
            away = out;
            drawDock();
        }
    } while (StillDown());
    movingTile = -1;
    gapX = -1;
    if (away) {
        int k = keptIndex(&t.file);
        if (k >= 0)
            removeKept(k);
    } else
        keepAt(&t.file, t.kind, insertionIndex(t.kind, p.h, &lineX));
    savePrefs();
    drawDock();
}

/* A click in the Dock: a quick click opens, a long press or Control-click shows the menu, a drag moves.
 * 1: another application came forward. */
static int handleClick(const EventRecord *e)
{
    Point p = e->where, q;

    if (helloUntil) {   /* a click ends the greeting */
        helloUntil = 0;
        drawDock();
        return 0;
    }
    SetPortWindowPort(window);
    GlobalToLocal(&p);
    int i = tileAt(p), mode = (e->modifiers & 0x1000) ? 1 : 0, result = 0;   /* 0x1000: controlKey */
    uint32_t pressedAt = TickCount();

    if (i == -2) {
        dockMenu(e->where);
        return 0;
    }
    if (i < 0)
        return 0;
    pressedTile = i;
    showTileName(-1);
    drawDock();
    q = p;
    while (!mode && StillDown()) {
        GetMouse(&q);
        if (q.h - p.h > 3 || p.h - q.h > 3 || q.v - p.v > 3 || p.v - q.v > 3)
            mode = 2;
        else if (TickCount() - pressedAt >= 30)
            mode = 1;
    }
    pressedTile = -1;
    drawDock();
    if (mode == 1)
        result = tileMenu(i);
    else if (mode == 2)
        moveTile(i);
    else if (tileAt(q) == i)
        result = openTile(i, e->modifiers);
    namedTile = -1;   /* the name shows again on the next look */
    return result;
}

static int flavorKind(const HFSFlavor *h)
{
    return h->fileType == 'APPL'   ? kindApp
           : h->fileType == 'disk' ? kindDisk
           : h->fileType == 'fold' ? kindFolder
                                   : kindDocument;
}

/* While files are dragged over the Dock: darken the tile that would take them, or show where they would go */
static pascal OSErr trackDrag(DragTrackingMessage message, WindowRef w, void *data, DragRef drag)
{
    HFSFlavor flavor;
    Size size = sizeof flavor;
    DragItemRef item;
    UInt16 n = 0;
    Point p, pinned;
    int tile = -1, line = -1;

    (void)data;
    if ((message == kDragTrackingEnterWindow || message == kDragTrackingInWindow) && !GetDragMouse(drag, &p, &pinned) &&
        !CountDragItems(drag, &n) && n && !GetDragItemReferenceNumber(drag, 1, &item) &&
        !GetFlavorData(drag, item, 'hfs ', &flavor, &size, 0)) {
        int kind = flavorKind(&flavor), i;
        SetPortWindowPort(w);
        GlobalToLocal(&p);
        i = tileAt(p);
        if (i >= 0 && overIcon(i, p) && tileAccepts(i, kind))
            tile = i;
        else if (p.v >= 0 && p.v < kDockHeight)
            insertionIndex(kind, p.h, &line);
    }
    if (tile != dropTile || line != gapX) {
        dropTile = tile;
        gapX = line;
        drawDock();
    }
    return 0;
}

/* The drop itself only takes note: the Finder is waiting for the Drag Manager, so the work comes after */
static pascal OSErr receiveDrop(WindowRef w, void *data, DragRef drag)
{
    UInt16 n = 0;
    Point p, pinned;
    int m = 0;

    (void)data;
    if (droppedCount || CountDragItems(drag, &n) || !n || GetDragMouse(drag, &p, &pinned))
        return -1;
    for (UInt16 k = 1; k <= n && m < kMaxDrops; k++) {
        DragItemRef item;
        HFSFlavor flavor;
        Size size = sizeof flavor;
        if (!GetDragItemReferenceNumber(drag, k, &item) && !GetFlavorData(drag, item, 'hfs ', &flavor, &size, 0))
            droppedFiles[m++] = flavor.fileSpec;
    }
    if (!m)
        return -1;
    SetPortWindowPort(w);
    GlobalToLocal(&p);
    dropPoint = p;
    droppedCount = m;
    return 0;
}

/* After the Drag Manager has returned. 1: another application came forward. */
static int handleDrop(void)
{
    int n = droppedCount, result = 0, lineX, i = tileAt(dropPoint), firstKind;
    FSSpec first = droppedFiles[0];

    droppedCount = 0;
    dropTile = gapX = -1;
    firstKind = kindOf(&first);
    if (i >= 0 && overIcon(i, dropPoint) && firstKind && tileAccepts(i, firstKind)) {
        Tile *t = tiles + i;
        if (t->kind == kindTrash) {   /* into the Trash; a disk is put away instead */
            for (int k = 0; k < n; k++)
                sendEvent(&finder, droppedFiles[k].parID == 1 ? 'fndr' : 'core',
                          droppedFiles[k].parID == 1 ? 'ptwy' : 'delo', droppedFiles + k, 1, NULL);
        } else if (t->kind == kindFinder)
            result = !sendEvent(&finder, 'aevt', 'odoc', droppedFiles, n, NULL) && bringToFront(&finder);
        else if (t->kind == kindApp)
            result = isRunning(t->psn)
                         ? !sendEvent(&t->psn, 'aevt', 'odoc', droppedFiles, n, NULL) && bringToFront(&t->psn)
                         : !launchApp(&t->file, droppedFiles, n);
        else   /* into a folder: the Finder moves or copies, as if dropped on the folder itself */
            sendEvent(&finder, 'core', 'move', droppedFiles, n, &t->file);
    } else {
        for (int k = n - 1; k >= 0; k--) {   /* backwards, so they end up in the order they were dragged */
            FSSpec f = droppedFiles[k];
            int kind = kindOf(&f);
            if (kind)
                keepAt(&f, kind, insertionIndex(kind, dropPoint.h, &lineX));
        }
        savePrefs();
    }
    drawDock();
    return result;
}

/* Launching the Dock again shows it, even when hiding is on */
static pascal OSErr reopenApp(const AppleEvent *e, AppleEvent *reply, int32_t data)
{
    (void)e;
    (void)reply;
    (void)data;
    showDock();
    return 0;
}

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Warray-bounds"
static int menuBarHeight(void)
{
    return GetMBarHeight();   /* low memory: GCC takes the fixed address for an array */
}
#pragma GCC diagnostic pop

/* About twice a second, more often near the Dock: what runs, where the screen and the Control Strip are, and what
 * is under the pointer */
static void watch(void)
{
    static uint32_t lastLook, leftAt;
    uint32_t now = TickCount();
    PSN front;
    Point mouse;
    Rect dock, zone;
    int i = -1;

    if (!GetFrontProcess(&front) && !samePSN(front, self))
        previous = front;
    if (helloUntil && now >= helloUntil) {   /* the greeting is over */
        helloUntil = 0;
        drawDock();
    }
    if (now - lastLook >= 30 || layoutDirty) {
        Rect s = (**GetMainDevice()).gdRect;
        int game = menuBarHeight() == 0 || !IsMenuBarVisible();   /* a game or a full-screen movie */
        lastLook = now;
        if (game != fullScreen) {
            fullScreen = game;
            if (game)
                hideDock();
            else if (!autoHide)
                showDock();
        }
        if (!game && !EqualRect(&s, &screen)) {
            screen = s;
            layoutDirty = 1;
        }
        if (!game) {
            int width = 2 * kPad + kSeparatorWidth + tileCount * slotWidth,
                left = (screen.left + screen.right - width) / 2, up = controlStripReaches(left, left + width);
            if (up != raised) {
                raised = up;
                layoutDirty = 1;
            }
        }
        if (refreshTiles() || layoutDirty) {
            layoutDirty = 0;
            layoutDock();
            drawDock();
        }
        if (launchedApp.name[0] && now - launchedAt >= 600) {   /* ten seconds is long enough to wait for a launch */
            launchedApp.name[0] = 0;
            drawDock();
        }
    }

    GetGlobalMouse(&mouse);   /* GetMouse on the hidden window gives no global point */
    SetRect(&dock, dockLeftEdge(), dockTop, dockLeftEdge() + dockWidth, dockTop + kDockHeight);
    if (visible && PtInRect(mouse, &dock)) {
        Point p = mouse;
        GlobalToLocal(&p);
        i = tileAt(p);
    }
    if (i < 0)
        i = -1;
    if (i != namedTile) {
        namedTile = i;
        showTileName(i);
    }
    if (autoHide && !fullScreen) {   /* hidden until the pointer reaches the bottom edge */
        zone = dock;
        InsetRect(&zone, -8, -8);
        zone.bottom = screen.bottom;   /* down to the edge it was called from, or it flickers */
        if (visible) {
            if (PtInRect(mouse, &zone))
                leftAt = now;
            else if (now - leftAt > 30)
                hideDock();
        } else if (mouse.v >= screen.bottom - 3 && mouse.h >= dock.left - 24 && mouse.h < dock.right + 24) {
            showDock();
            leftAt = now;
        }
    }
    InsetRect(&dock, -32, -32);
    pointerNear = visible && PtInRect(mouse, &dock);
}

int main(void)
{
    toolbox();
    if (GetCurrentProcess(&self))
        return 1;
    appName = "Ptolemy Dock";
    appAbout = "Version 1.0. Click a tile to open it. Drag files in to keep them and out to remove them; "
               "Control-click a tile for its menu.";
    menubar();
    screen = (**GetMainDevice()).gdRect;
    {
        short vRefNum;
        haveTrash = !FindFolder(-32768, 'trsh', 0, &vRefNum, &trashDirID) &&
                    !FSMakeFSSpec(vRefNum, trashDirID, (ConstStringPtr)"", &trashFolder);
    }
    loadPrefs();
    if (havePrefs && !startupAsked) {   /* Open at Startup on, once; the Dock menu turns it off, and one removed by
                                         * hand from Startup Items stays removed */
        setStartup(1);
        startupAsked = 1;
        savePrefs();
    }
    refreshTiles();

    Rect r = { 100, 100, 100 + kDockHeight, 300 };
    if (CreateNewWindow(8, 0, &r, &window) || !window)   /* kUtilityWindowClass: floats above every application */
        return 2;
    lifecycle();
    AEInstallEventHandler('aevt', 'rapp', NewAEEventHandlerUPP(reopenApp), 0, 0);
    DragTrackingHandlerUPP tracking = NewDragTrackingHandlerUPP(trackDrag);
    DragReceiveHandlerUPP receiving = NewDragReceiveHandlerUPP(receiveDrop);
    InstallTrackingHandler(tracking, window, NULL);
    InstallReceiveHandler(receiving, window, NULL);
    layoutDock();
    if (!autoHide)
        showDock();
    bringToFront(&finder);

    while (!done) {
        EventRecord e = { 0 };
        WindowPtr w = NULL;
        /* sleep long when idle, short while the pointer is near or the Dock waits at the edge */
        if (WaitNextEvent(everyEvent, &e, autoHide && !visible ? 6 : pointerNear ? 2 : 30, NULL)) {
            key(&e);
            if (e.what == kHighLevelEvent)
                AEProcessAppleEvent(&e);
            else if (e.what == updateEvt) {
                w = (WindowPtr)e.message;
                BeginUpdate(w);
                if (w == window)
                    drawDock();
                EndUpdate(w);
            } else if (e.what == mouseDown) {
                short part = FindWindow(e.where, &w);
                if (part == inMenuBar)
                    choose(MenuSelect(e.where));
                else if (w == window && part == inContent && !handleClick(&e))
                    returnFocus();
            }
        }
        if (droppedCount && !handleDrop())
            returnFocus();
        if (!done)
            watch();
    }
    RemoveReceiveHandler(receiving, window);
    RemoveTrackingHandler(tracking, window);
    releaseTileIcons();
    DisposeWindow(window);
    return 0;
}
