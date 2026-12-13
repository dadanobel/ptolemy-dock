/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the Dock and Pointer Lab share: start-up, a few drawing helpers, the standard menus and the About box. */
#pragma once
#ifdef PT_CARBON
#include <Carbon/Carbon.h>
typedef long LabLong;
#define SetPort(w) SetPortWindowPort(w)
#else
#include <Types.h>
#include <stdint.h>
typedef int32_t LabLong;
#include <Quickdraw.h>
#include <Windows.h>
#include <Events.h>
#include <Files.h>
#include <Processes.h>
#include <Fonts.h>
#include <Dialogs.h>
#include <Menus.h>
#include <TextEdit.h>
#endif
#include <stdio.h>
#include <stdint.h>
#include <string.h>

static WindowPtr window;
static int done;

/* A C string as a Pascal string, cut at 255 characters */
static void pas(Str255 p, const char *s)
{
    size_t n = strlen(s);
    p[0] = n > 255 ? 255 : n;
    memcpy(p + 1, s, p[0]);
}

static void toolbox(void)
{
#if !defined(PT_CARBON) && !TARGET_API_MAC_CARBON
    InitGraf(&qd.thePort);
    InitFonts();
    InitWindows();
    InitMenus();
    TEInit();
    InitDialogs(NULL);
#endif
    InitCursor();
}

/* The pen colour, as 0xRRGGBB */
static void ink(unsigned rgb)
{
    RGBColor v = { 257 * (rgb >> 16), 257 * ((rgb >> 8) & 255), 257 * (rgb & 255) };
    RGBForeColor(&v);
}

static void bar(int x, int y, int width, int height, unsigned rgb)
{
    Rect r = { y, x, y + height, x + width };
    ink(rgb);
    PaintRect(&r);
}

__attribute__((unused)) static void label(int x, int y, const char *s, short size, unsigned color)
{
    Str255 p;
    pas(p, s);
    ink(color);
    TextFont(1);
    TextSize(size);
    MoveTo(x, y);
    DrawString(p);
}

/* 'oapp' and 'quit': the two Apple Events every application answers */
static pascal OSErr application(const AppleEvent *a, AppleEvent *reply, LabLong quit)
{
    (void)a;
    (void)reply;
    if (quit)
        done = 1;
    return 0;
}

static void lifecycle(void)
{
    AEEventHandlerUPP handler = NewAEEventHandlerUPP(application);
    AEInstallEventHandler('aevt', 'oapp', handler, 0, 0);
    AEInstallEventHandler('aevt', 'quit', handler, 1, 0);
}

/* The key of a keyDown event, 0 for anything else; Command-Q and Command-W quit */
static int key(const EventRecord *ev)
{
    if (ev->what != keyDown)
        return 0;
    int k = ev->message & 255;
    if ((ev->modifiers & cmdKey) && (k == 'q' || k == 'Q' || k == 'w' || k == 'W'))
        done = 1;
    return k;
}

#ifndef PT_CARBON
#if !TARGET_API_MAC_CARBON
/* Optional system calls, looked up at run time (Mac OS 8.5 and later) */
static ConnectionID load(const char *name)
{
    ConnectionID id = NULL;
    Str255 n, err;
    Ptr entry;

    pas(n, name);
    return GetSharedLibrary(n, kPowerPCArch, kReferenceCFrag, &id, &entry, err) ? NULL : id;
}

static void *function(ConnectionID id, const char *name)
{
    Str255 n;
    Ptr p = NULL;
    SymClass c;

    pas(n, name);
    if (!id || FindSymbol(id, n, &p, &c) || c != 2)   /* 2: kTVectorCFragSymbol */
        return NULL;
    return p;
}

static void *api(const char *name)
{
    static const char *libs[] = { "InterfaceLib", "AppearanceLib", "MenusLib", "WindowsLib", "DialogsLib",
                                  "ControlStripLib" };
    for (unsigned i = 0; i < sizeof libs / sizeof *libs; i++) {
        void *p = function(load(libs[i]), name);
        if (p)
            return p;
    }
    return NULL;
}
#endif

/* Apple, File and Edit menus, as every Mac OS application has them */
static const char *appName, *appAbout;

static void menubar(void)
{
    Str255 t;
    MenuHandle m;

    t[0] = 1;
    t[1] = 0x14;   /* the apple */
    if ((m = NewMenu(128, t))) {
        pas(t, "x;(-");
        AppendMenu(m, t);
        pas(t, "About ");
        memcpy(t + 1 + t[0], appName, strlen(appName));
        t[0] += strlen(appName);
        t[++t[0]] = 0xc9;   /* the ellipsis in Mac Roman */
        SetMenuItemText(m, 1, t);
        AppendResMenu(m, 'DRVR');
        InsertMenu(m, 0);
    }
    pas(t, "File");
    if ((m = NewMenu(129, t))) {
        pas(t, "Quit/Q");
        AppendMenu(m, t);
        InsertMenu(m, 0);
    }
    pas(t, "Edit");
    if ((m = NewMenu(130, t))) {
        pas(t, "(Undo/Z;(-;(Cut/X;(Copy/C;(Paste/V;(Clear");
        AppendMenu(m, t);
        InsertMenu(m, 0);
    }
    DrawMenuBar();
}

#if TARGET_API_MAC_CARBON
OSErr StandardAlert(SInt16, ConstStr255Param, ConstStr255Param, const void *, SInt16 *);   /* CarbonLib */
#endif

static void about(void)
{
#if TARGET_API_MAC_CARBON
    OSErr (*alert)(SInt16, ConstStr255Param, ConstStr255Param, const void *, SInt16 *) = StandardAlert;
#else
    OSErr (*alert)(short, ConstStr255Param, ConstStr255Param, const void *, short *) = api("StandardAlert");
#endif
    Str255 a, b;
    SInt16 hit;

    pas(a, appName);
    pas(b, appAbout);
    if (!alert || alert(1, a, b, NULL, &hit))   /* 1: kAlertNoteAlert */
        SysBeep(1);
}

static void choose(long c)
{
    short id = c >> 16, item = c & 65535;

    if (id == 128 && item == 1)
        about();
#if !TARGET_API_MAC_CARBON
    else if (id == 128 && item > 2) {
        Str255 n;
        GetMenuItemText(GetMenuHandle(128), item, n);
        OpenDeskAcc(n);
    } else if (id == 130)
        SystemEdit(item - 1);
#endif
    else if (id == 129)
        done = 1;
    HiliteMenu(0);
}
#else
static const char *appName, *appAbout;
static void menubar(void) {}
static void choose(long c) { (void)c; }
#endif
