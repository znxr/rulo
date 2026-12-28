#pragma once
#include "font.hpp"
#include <functional>
#define DBL_MAX __DBL_MAX__
#define FLT_MAX __FLT_MAX__
#define Style MacStyle
#define wide MacWide
#import <Cocoa/Cocoa.h>
#import <IOSurface/IOSurface.h>
#import <QuartzCore/QuartzCore.h>
#undef Style
#undef wide
#undef Nil

struct Display;
@interface RuloView : NSView <NSTextInputClient, NSWindowDelegate, NSApplicationDelegate>
@property Display *d;
@property NSUInteger marked;
@end

struct Display {
    NSWindow *win = nil;
    RuloView *view = nil;
    int w = 1200, h = 760, cursor = 0, lines = 3;
    bool dead = false, nested = false;
    std::array<int, 4> also{-1, -1, -1, -1};
    vector<u32> shown;
    std::function<void()> refresh;

    std::deque<Event> queue;
    std::deque<string> files;
    Event last{};
    IOSurfaceRef pages[2]{};
    int page = 0;
    double wheel[2]{};
    NSInteger owned = -1;
    u32 caption = ~0u;
    string pasted;

    template <class T> static void put(Event &e, int at, T v) { memcpy(e.b + at, &v, sizeof v); }
    static u16 mods(NSEventModifierFlags f) { return bool(f & NSEventModifierFlagShift) | bool(f & NSEventModifierFlagCommand) << 2 | bool(f & NSEventModifierFlagOption) << 3; }
    float dpi() const { return win ? win.backingScaleFactor : NSScreen.mainScreen.backingScaleFactor; }
    Event &push(u8 type, u8 detail = 0, u32 key = 0, NSEvent *from = nil) {
        Event e{{type, detail, 3}};
        NSPoint p = view ? [view convertPoint:win.mouseLocationOutsideOfEventStream fromView:nil] : NSZeroPoint;
        if (from && from.type != NSEventTypeKeyDown) p = [view convertPoint:from.locationInWindow fromView:nil];
        put<u32>(e, 4, u32(NSProcessInfo.processInfo.systemUptime * 1000));
        put<u32>(e, 8, key);
        put<i16>(e, 24, i16(std::clamp(p.x * dpi(), -30000., 30000.)));
        put<i16>(e, 26, i16(std::clamp(p.y * dpi(), -30000., 30000.)));
        put<u16>(e, 28, from ? mods(from.modifierFlags) : 0);
        return queue.emplace_back(e);
    }
    void resized(NSSize s) {
        Event &e = push(22);
        put<u16>(e, 20, u16(lround(s.width * dpi())));
        put<u16>(e, 22, u16(lround(s.height * dpi())));
        if (nested && refresh) refresh();
    }
    void scrolled(NSEvent *e) {
        bool fine = e.hasPreciseScrollingDeltas;
        double by[] = {e.scrollingDeltaY / (fine ? 27 : 1. / 3), e.scrollingDeltaX / (fine ? 90 : 1)};
        for (int side : {0, 1}) {
            int n = wheel[side] += by[side];
            if (!n) continue;
            wheel[side] -= n;
            Event &o = push(4, side ? n > 0 ? 6 : 7 : n > 0 ? 4 : 5, 0, e);
            o.b[2] = u8(std::min(abs(n), 60));
        }
    }
    static void woken(CFFileDescriptorRef, CFOptionFlags, void *) {
        [NSApp postEvent:[NSEvent otherEventWithType:NSEventTypeApplicationDefined location:NSZeroPoint modifierFlags:0 timestamp:0 windowNumber:0 context:nil subtype:0 data1:0 data2:0] atStart:NO];
    }
    void pump(int timeout) {
        CFFileDescriptorRef watch[4]{};
        if (timeout) for (int i = 0; i < 4; i++) if (also[i] >= 0) {
            watch[i] = CFFileDescriptorCreate(nullptr, also[i], false, woken, nullptr);
            CFFileDescriptorEnableCallBacks(watch[i], kCFFileDescriptorReadCallBack);
            CFRunLoopSourceRef s = CFFileDescriptorCreateRunLoopSource(nullptr, watch[i], 0);
            CFRunLoopAddSource(CFRunLoopGetMain(), s, kCFRunLoopDefaultMode);
            CFRelease(s);
        }
        nested = true;
        for (NSDate *until = !timeout ? NSDate.distantPast : timeout < 0 ? NSDate.distantFuture : [NSDate dateWithTimeIntervalSinceNow:timeout / 1000.];; until = NSDate.distantPast) {
            NSEvent *e = [NSApp nextEventMatchingMask:NSEventMaskAny untilDate:until inMode:NSDefaultRunLoopMode dequeue:YES];
            if (!e) break;
            [NSApp sendEvent:e];
        }
        nested = false;
        for (auto f : watch) if (f) { CFFileDescriptorInvalidate(f); CFRelease(f); }
        if (owned >= 0 && NSPasteboard.generalPasteboard.changeCount != owned) { owned = -1; push(29); }
    }
    bool next(Event &e, int timeout) {
        if (!nested) @autoreleasepool {
            pump(0);
            if (queue.empty() && timeout) pump(timeout);
        }
        if (queue.empty()) return false;
        e = last = queue.front();
        queue.pop_front();
        lines = e.b[2];
        return true;
    }
    bool open();
    void create(const string &title, u32);
    void setTitle(const string &t) { win.title = @(t.c_str()); }
    static NSCursor *shape(int c) { return c == 1 ? NSCursor.resizeLeftRightCursor : c == 2 ? NSCursor.IBeamCursor : NSCursor.arrowCursor; }
    void point(int c) {
        if (c == cursor) return;
        cursor = c;
        [shape(c) set];
    }
    void image(const vector<u32> &px) {
        if (px.size() != size_t(w) * h || shown == px) return;
        IOSurfaceRef &s = pages[page ^= 1];
        if (!s || IOSurfaceGetWidth(s) != size_t(w) || IOSurfaceGetHeight(s) != size_t(h)) {
            if (s) CFRelease(s);
            s = IOSurfaceCreate((__bridge CFDictionaryRef) @{(id)kIOSurfaceWidth: @(w), (id)kIOSurfaceHeight: @(h), (id)kIOSurfaceBytesPerElement: @4, (id)kIOSurfacePixelFormat: @((unsigned)'BGRA')});
            if (!s) return;
            CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
            CFPropertyListRef list = CGColorSpaceCopyPropertyList(space);
            IOSurfaceSetValue(s, kIOSurfaceColorSpace, list);
            CFRelease(list);
            CFRelease(space);
        }
        IOSurfaceLock(s, 0, nullptr);
        auto base = (char *)IOSurfaceGetBaseAddress(s);
        size_t stride = IOSurfaceGetBytesPerRow(s);
        for (int y = 0; y < h; y++) {
            auto to = (u32 *)(base + y * stride);
            auto from = &px[size_t(y) * w];
            for (int i = 0; i < w; i++) to[i] = from[i] | 0xff000000;
        }
        IOSurfaceUnlock(s, 0, nullptr);
        [CATransaction begin];
        [CATransaction setDisableActions:YES];
        view.layer.contentsScale = dpi();
        view.layer.contents = (__bridge id)s;
        [CATransaction commit];
        if (u32 c = px[0] & 0xffffff; c != caption) {
            caption = c;
            win.backgroundColor = [NSColor colorWithSRGBRed:(c >> 16) / 255. green:(c >> 8 & 255) / 255. blue:(c & 255) / 255. alpha:1];
            win.appearance = [NSAppearance appearanceNamed:(c >> 8 & 255) < 128 ? NSAppearanceNameDarkAqua : NSAppearanceNameAqua];
        }
        shown = px;
    }
    void own(const string &text, u32) {
        NSPasteboard *b = NSPasteboard.generalPasteboard;
        [b clearContents];
        [b setString:@(text.c_str()) forType:NSPasteboardTypeString];
        owned = b.changeCount;
    }
    void ask(u32) {
        NSString *s = [NSPasteboard.generalPasteboard stringForType:NSPasteboardTypeString];
        pasted = s ? s.UTF8String : "";
        push(31);
    }
    void offer(const Event &, const string &) {}
    std::optional<string> receive(const Event &) { return std::move(pasted); }
    bool closing(const Event &) const { return true; }
    void loadKeys() {}
    u32 sym(u8, u16) const { return last.at<u32>(8); }
};

@implementation RuloView
- (BOOL)isFlipped { return YES; }
- (BOOL)acceptsFirstResponder { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent *)e { return YES; }
- (void)setFrameSize:(NSSize)s { [super setFrameSize:s]; if (_d) _d->resized(s); }
- (void)viewDidChangeBackingProperties { [super viewDidChangeBackingProperties]; if (_d) { _d->push(127); _d->resized(self.frame.size); } }
- (void)mouseDown:(NSEvent *)e { _d->push(4, e.modifierFlags & NSEventModifierFlagControl ? 3 : 1, 0, e); }
- (void)mouseUp:(NSEvent *)e { _d->push(5, 1, 0, e); }
- (void)rightMouseDown:(NSEvent *)e { _d->push(4, 3, 0, e); }
- (void)rightMouseUp:(NSEvent *)e { _d->push(5, 3, 0, e); }
- (void)mouseMoved:(NSEvent *)e { _d->push(6, 0, 0, e); }
- (void)mouseDragged:(NSEvent *)e { _d->push(6, 0, 0, e); }
- (void)cursorUpdate:(NSEvent *)e { [Display::shape(_d->cursor) set]; }
- (void)scrollWheel:(NSEvent *)e { _d->scrolled(e); }
- (void)keyDown:(NSEvent *)e {
    static const std::pair<int, u32> keys[] = {{127, 0xff08}, {9, 0xff09}, {25, 0xff09}, {13, 0xff0d}, {3, 0xff0d}, {27, 0xff1b}, {NSUpArrowFunctionKey, 0xff52}, {NSDownArrowFunctionKey, 0xff54}, {NSLeftArrowFunctionKey, 0xff51}, {NSRightArrowFunctionKey, 0xff53}, {NSDeleteFunctionKey, 0xffff}, {NSHomeFunctionKey, 0xff50}, {NSEndFunctionKey, 0xff57}, {NSPageUpFunctionKey, 0xff55}, {NSPageDownFunctionKey, 0xff56}};
    NSString *s = e.charactersIgnoringModifiers;
    int c = s.length ? [s characterAtIndex:0] : 0;
    if (!_marked) {
        for (auto [from, to] : keys) if (c == from) { _d->push(2, 0, to, e); return; }
        if (c >= NSF1FunctionKey && c <= NSF12FunctionKey) { _d->push(2, 0, 0xffbe + c - NSF1FunctionKey, e); return; }
        if (e.modifierFlags & NSEventModifierFlagCommand) { if (c > 32 && c < 127) _d->push(2, 0, c, e); return; }
    }
    [self interpretKeyEvents:@[e]];
}
- (void)insertText:(id)text replacementRange:(NSRange)r {
    _marked = 0;
    NSString *s = [text isKindOfClass:NSAttributedString.class] ? [text string] : text;
    string o = s.UTF8String;
    for (size_t i = 0; i < o.size();) if (u32 c = decode(o, i); c >= 32 && c != 127) _d->push(2, 0, c < 256 ? c : 0x1000000 | c);
}
- (void)doCommandBySelector:(SEL)s {}
- (void)setMarkedText:(id)text selectedRange:(NSRange)s replacementRange:(NSRange)r { _marked = [text length]; }
- (void)unmarkText { _marked = 0; }
- (BOOL)hasMarkedText { return _marked > 0; }
- (NSRange)markedRange { return _marked ? NSMakeRange(0, _marked) : NSMakeRange(NSNotFound, 0); }
- (NSRange)selectedRange { return NSMakeRange(0, 0); }
- (NSArray *)validAttributesForMarkedText { return @[]; }
- (NSAttributedString *)attributedSubstringForProposedRange:(NSRange)r actualRange:(NSRangePointer)a { return nil; }
- (NSUInteger)characterIndexForPoint:(NSPoint)p { return NSNotFound; }
- (NSRect)firstRectForCharacterRange:(NSRange)r actualRange:(NSRangePointer)a { return {NSEvent.mouseLocation, {1, 20}}; }
- (BOOL)windowShouldClose:(NSWindow *)w { _d->push(33); return NO; }
- (NSApplicationTerminateReply)applicationShouldTerminate:(NSApplication *)a { _d->push(33), Display::woken(nullptr, 0, nullptr); return NSTerminateCancel; }
- (void)application:(NSApplication *)a openURLs:(NSArray<NSURL *> *)urls { for (NSURL *u in urls) if (u.isFileURL) { _d->files.push_back(u.fileSystemRepresentation); _d->push(126), Display::woken(nullptr, 0, nullptr); } }
@end

inline bool Display::open() {
    @autoreleasepool {
        [NSUserDefaults.standardUserDefaults registerDefaults:@{@"ApplePressAndHoldEnabled": @NO, @"NSTreatUnknownArgumentsAsOpen": @"NO"}];
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
        NSMenu *bar = [NSMenu new], *menu = [NSMenu new];
        [menu addItemWithTitle:@"Hide Rulo" action:@selector(hide:) keyEquivalent:@"h"];
        [menu addItemWithTitle:@"Minimize" action:@selector(performMiniaturize:) keyEquivalent:@"m"];
        [menu addItemWithTitle:@"Quit Rulo" action:@selector(terminate:) keyEquivalent:@"q"];
        [bar addItemWithTitle:@"" action:nil keyEquivalent:@""].submenu = menu;
        NSApp.mainMenu = bar;
    }
    return true;
}
inline void Display::create(const string &title, u32) {
    @autoreleasepool {
        float k = dpi();
        NSRect area = NSScreen.mainScreen.visibleFrame;
        NSRect r = NSMakeRect(0, 0, std::min<double>(w / k, area.size.width), std::min<double>(h / k, area.size.height - 28));
        view = [[RuloView alloc] initWithFrame:r];
        win = [[NSWindow alloc] initWithContentRect:r styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable backing:NSBackingStoreBuffered defer:NO];
        win.releasedWhenClosed = NO;
        win.titlebarAppearsTransparent = YES;
        win.delegate = view;
        view.wantsLayer = YES;
        view.layer.opaque = YES;
        view.layer.contentsGravity = kCAGravityTopLeft;
        view.d = this;
        win.contentView = view;
        [view addTrackingArea:[[NSTrackingArea alloc] initWithRect:NSZeroRect options:NSTrackingMouseMoved | NSTrackingCursorUpdate | NSTrackingActiveInKeyWindow | NSTrackingInVisibleRect owner:view userInfo:nil]];
        setTitle(title);
        [win center];
        [win makeFirstResponder:view];
        [win makeKeyAndOrderFront:nil];
        w = lround(view.frame.size.width * k), h = lround(view.frame.size.height * k);
        NSApp.delegate = view;
        [NSApp finishLaunching];
        [NSApp activateIgnoringOtherApps:YES];
    }
}
