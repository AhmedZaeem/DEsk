// RED RONIN · the dojo's gate, as the login (SDDM)
//
// The picture is DEsk's own lock screen at rest on a rainy night, so the
// login and the lock are the same place, made by scripts/redronin-greeter.sh
// with desk-preview in parts at one size, one hour and one weather:
// assets/door.png the door at rest; room.png the room through the opening
// with the door slid into the wall; leaf.png the door's leaf with the board
// and its slot on it; front.png the noren hanging in front of the leaf;
// key.png the key going round; weather.png the rain over all of it. Where
// each lands is in theme.conf, as fractions of the picture.
//
// The password goes into the slot of the brass plate: its fourteen lamps
// are the ones drawn on the door, lit one a letter as the lock lights them;
// past thirteen the row moves along under the plate's lip. Return leans in
// to the key and tries it while a light runs along the slot; let in, the
// key goes round and the leaf slides into the wall, the room's light behind
// it; told no, the key comes back, the slot goes red and shakes.
//
// SDDM closes the greeter's window the moment the login is good (its
// loginSucceeded is wired to the view's close before this file is loaded),
// so the window keeps itself open the little while the door takes (well
// under a second, then it closes itself; SDDM stops the greeter only five
// seconds after the session has started).
//
// Every screen is the whole gate. SDDM makes one window a screen, each with
// its own QML engine, and calls one of them "primary" -- whatever the X
// server says at the start, often not the screen in front of you -- so no
// screen here is special: each shows the door, its slot and its tags, and
// they share one slot through SDDM's config object (the one thing all the
// windows hold in common; the dojo* keys, written here and nowhere else):
// the letters typed, what the door is doing, the session picked. The keys
// go to the screen the pointer is on (going onto a screen takes them there);
// before the pointer has moved, to theme.conf's startScreen, else the
// largest screen (a landscape one first, then the laptop's own, then the
// leftmost). Let in, every door opens and every window closes itself.
import QtQuick
import QtQuick.Window

Rectangle {
    id: root
    width: 1920; height: 1080
    color: "#050404"

    // the theme's (theme.conf, written by scripts/redronin-greeter.sh), else Ronin Night's
    readonly property color amber: config.light ? config.light : "#FFB04A"
    readonly property color lacquerRed: config.alert ? config.alert : "#7A0C10"
    readonly property color paper: config.paper ? config.paper : "#EFE6D2"
    readonly property string serif: "Noto Serif CJK JP"

    // ── test mode only (sddm-greeter --test-mode, which has no daemon; its
    // options are its own, so these are theme.conf keys, read in test mode
    // and nowhere else) ──
    //   testType=N     N letters in the slot at the start
    //   testEnter=MS   press Return MS ms after the start
    //   testSay=ok|no  what the "daemon" answers, 400 ms after Return
    //   testSlow=K     every move K times slower (for filming it)
    //   testGrow=MS    one more letter every MS ms, as if typed
    //   testCaps=1     Caps Lock as if it were on
    //   (testSay unset: the "daemon" never answers, as SDDM may not)
    //   testGiveUp=MS  how long an unanswered login waits (30 s otherwise)
    //   testEscape=MS  press Escape MS ms after the start
    //   testNoSession=1  as if there were no session to start
    //   testLateNo=MS  the "daemon" says no MS ms after the start, whatever
    //                  is going on (a late answer, after giving up)
    //   testPointer=N@MS ...  the pointer moves onto screen N (its index in
    //                  Qt.application.screens, or its name) MS ms after the
    //                  start; a bare N is at 1000 ms; several, space-separated
    //   testMapUnder=N@MS  screen N's window has the pointer come under it
    //                  without moving (as X does when a window maps)
    //   testFocus=N@MS  screen N's window is given focus (as SDDM activates
    //                  its primary window, late)
    //   testFocusDelay=MS  the window with the keys takes the focus back MS
    //                  ms after it is asked (a slow window system)
    readonly property bool testMode: Qt.application.arguments.indexOf("--test-mode") >= 0
    function testArg(name, fallback) {
        if (!testMode) return fallback
        var v = config["test" + name.charAt(0).toUpperCase() + name.substring(1)]
        return v === undefined || v === "" ? fallback : v
    }
    readonly property real slow: Math.max(1, Number(testArg("slow", 1)))
    function ms(t) { return Math.round(t * 1000 * slow) }

    // ── the screens: this window's, and the one the keys go to ──
    // this window's screen, as SDDM gave it (screenModel holds that one
    // screen alone): Screen.name says only where the window is, and before
    // it is anywhere, the primary screen
    property string sddmScreen: ""
    Repeater {
        model: typeof screenModel === "undefined" ? 0 : screenModel
        delegate: Item {
            visible: false
            Component.onCompleted: if (index === 0) root.sddmScreen = model.name
        }
    }
    readonly property string me: sddmScreen !== "" ? sddmScreen : Screen.name
    function screenOf(name) {
        var s = root.allScreens()
        for (var i = 0; i < s.length; i++) if (s[i].name === name) return s[i]
        return null
    }
    // (QtQuick's Qt.application has them; qmllint knows only QtQml's)
    function allScreens() { return Qt.application["screens"] || [] }
    readonly property bool isActive: me !== "" && String(config.dojoActive || "") === me
    // where the keys go before the pointer says: theme.conf's startScreen,
    // else the largest (landscape first, then the laptop's, then leftmost)
    function startName() {
        var s = root.allScreens(), want = String(config.startScreen || "")
        if (!s || s.length === 0) return me
        var best = -1, bestKey = null
        for (var i = 0; i < s.length; i++) {
            if (want !== "" && s[i].name === want) return want
            var key = [s[i].width * s[i].height, s[i].width >= s[i].height ? 1 : 0,
                       /^(eDP|LVDS|DSI)/.test(s[i].name) ? 1 : 0, -s[i].virtualX, -s[i].virtualY]
            var better = bestKey === null
            for (var j = 0; !better && j < key.length; j++) {
                if (key[j] !== bestKey[j]) { better = key[j] > bestKey[j]; break }
            }
            if (better) { best = i; bestKey = key }
        }
        return s[best].name
    }
    // the keys come here: the screen the pointer went onto, or the window
    // that was given them
    function takeOver(by) {
        if (leaving || me === "") return
        config.dojoBy = by
        if (!isActive) config.dojoActive = me
        askFocus()
        pw.forceActiveFocus()
    }
    // the letters so far, into this window's field when the keys come here
    function syncIn() {
        var t = String(config.dojoText || "")
        if (pw.text !== t) pw.text = t
        pw.cursorPosition = pw.length
        pw.forceActiveFocus()
    }
    onIsActiveChanged: {
        if (!isActive) {
            // (no copy of the letters left where the keys are not)
            pw.text = ""
            return
        }
        syncIn()
        console.log("dojo: the keys are on " + me + " (" + String(config.dojoBy || "start") + ")")
    }

    // ── the keys and the window system's focus always agree. The keys move
    // only by intent: the start, the pointer moved onto a screen, a click.
    // Focus follows them: a window given focus without the keys (SDDM
    // activates its "primary" one as it is mapped, whenever that is) hands
    // it to the window that has them; if that cannot take it (focus stays
    // here 300 ms on), the keys come here, so nothing typed is ever lost ──
    property bool settled: false
    Timer {
        interval: 400; running: true
        onTriggered: {
            if (String(config.dojoBy || "") !== "pointer" && root.me === root.startName())
                root.takeOver("start")
            root.settled = true
            Qt.callLater(root.focusCheck)
        }
    }
    // (test mode: testFocus=NAME@MS gives a window focus late, as SDDM's
    // activation does; the "window system" there is config.dojoFakeFocus)
    readonly property bool fakeFocused: testMode && String(config.dojoFakeFocus || "") === me && me !== ""
    function focused() { return (root.Window.window && root.Window.window.active) || fakeFocused }
    function askFocus() {
        var w = root.Window.window
        if (testMode && String(config.dojoFakeFocus || "") !== "") config.dojoFakeFocus = me
        if (w && !w.active) w.requestActivate()
    }
    function focusCheck() {
        if (!focused() || leaving) return
        if (isActive) { pw.forceActiveFocus(); return }
        var holder = String(config.dojoActive || "")
        // (focus before any window has begun: the start screen gets the keys)
        if (holder === "") { config.dojoActive = holder = startName() }
        if (holder === me) { pw.forceActiveFocus(); return }
        if (screenOf(holder) === null) { takeOver("focus"); return }
        // (no ping-pong: three asks within 2 s, from any window, and the
        // keys stay with the window that has the focus)
        var now = Date.now()
        if (now - Number(config.dojoAskSince || 0) > 2000) { config.dojoAskSince = now; config.dojoAskN = 0 }
        config.dojoAskN = Number(config.dojoAskN || 0) + 1
        if (config.dojoAskN > 3) {
            console.log("dojo: focus asked for too often; the keys stay with " + me + ", which has it")
            focusFix.stop()
            takeOver("focus")
            return
        }
        console.log("dojo: " + me + " has focus without the keys; handing it to " + holder)
        config.dojoFocusAsk = Number(config.dojoFocusAsk || 0) + 1
        focusFix.restart()
    }
    Timer {
        id: focusFix; interval: 300
        onTriggered: if (root.focused() && !root.isActive) root.takeOver("focus")
    }
    readonly property int focusAsk: Number(config.dojoFocusAsk || 0)
    // (each a moment later, never inside another window's change: a write
    // to config made while this window is still handling one is lost to it)
    onFocusAskChanged: if (isActive && !leaving) askTimer.restart()
    // (test mode: testFocusDelay=MS, a window system slow to move the focus)
    Timer { id: askTimer; interval: Math.max(0, Number(root.testArg("focusDelay", 0))); onTriggered: if (root.isActive && !root.leaving) root.askFocus() }
    onFakeFocusedChanged: Qt.callLater(focusCheck)
    Connections {
        target: root.Window.window
        ignoreUnknownSignals: true
        function onActiveChanged() { Qt.callLater(root.focusCheck) }
    }

    // going onto this screen brings the keys here: the pointer moved, not a
    // window mapped under it (X sends an enter for that, and it would put
    // the keys wherever the server parked the pointer at boot), and only
    // once the windows have settled
    property point lastPointer: Qt.point(-1, -1)
    function pointerAt(x, y) {
        if (!settled) return
        if (lastPointer.x < 0) { lastPointer = Qt.point(x, y); return }
        if (Math.abs(x - lastPointer.x) + Math.abs(y - lastPointer.y) < 1) return
        lastPointer = Qt.point(x, y)
        if (!isActive) takeOver("pointer")
    }

    // ── the window on its screen's own place (X11: SDDM sets it once from
    // the screen; a screen turned, or moved, after that is caught here) ──
    function rectOf(sc) { return sc ? sc.virtualX + "," + sc.virtualY + " " + sc.width + "x" + sc.height : "?" }
    readonly property string screenRect: Screen.virtualX + "," + Screen.virtualY + " " + Screen.width + "x" + Screen.height
    onScreenRectChanged: placeTimer.restart()
    onMeChanged: placeTimer.restart()
    Timer { id: placeTimer; interval: 250; running: true; onTriggered: root.place() }
    function place() {
        var w = root.Window.window, sc = screenOf(me)
        if (!w) return
        w.title = "dojo · " + me
        if (Qt.platform.pluginName !== "xcb" || !sc || sc.width <= 0 || sc.height <= 0) return
        if (w.x !== sc.virtualX || w.y !== sc.virtualY || w.width !== sc.width || w.height !== sc.height) {
            console.log("dojo: " + root.me + " window " + w.x + "," + w.y + " " + w.width + "x" + w.height
                        + " laid on its screen, " + rectOf(sc))
            w.x = sc.virtualX; w.y = sc.virtualY
            w.width = sc.width; w.height = sc.height
        }
    }

    // the session: shared once somebody picks one (a tag on any screen)
    property int localSession: sessionModel.lastIndex
    readonly property int sessionIndex: config.dojoSession !== undefined && config.dojoSession !== ""
        ? Number(config.dojoSession) : localSession
    property bool picked: false

    // what the door is doing, on every screen: "" waiting, "checking" leant
    // in to the key, "opening" let in, "failed" told no (the slot red a moment)
    readonly property string state_: String(config.dojoState || "")
    function setState(s) { config.dojoState = s }
    readonly property bool busy: state_ === "checking" || state_ === "opening"

    // the sessions' names, through the model's "name" role (it has no DisplayRole)
    property var sessionNames: []
    Repeater {
        model: sessionModel
        delegate: Item {
            visible: false
            Component.onCompleted: {
                var a = root.sessionNames.slice()
                a[index] = model.name
                root.sessionNames = a
            }
        }
    }
    // who logs in: the one SDDM remembers, else the first it lists (a first
    // boot remembers nobody)
    property string firstUser: ""
    Repeater {
        model: userModel
        delegate: Item {
            visible: false
            Component.onCompleted: if (index === 0) root.firstUser = model.name
        }
    }
    readonly property string who: userModel.lastUser ? userModel.lastUser : firstUser

    // DEsk first (theme.conf defaultSession), unless somebody chooses
    onSessionNamesChanged: {
        if (picked) return
        var want = config.defaultSession || "DEsk"
        var i = sessionNames.indexOf(want)
        if (i >= 0) { localSession = i; picked = true }
    }

    // a click anywhere that is not a tag gives the slot the keys back
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        // (and the pointer's moves, which bring the keys: see pointerAt)
        hoverEnabled: true
        onPositionChanged: function(mouse) { root.pointerAt(mouse.x, mouse.y) }
        onExited: root.lastPointer = Qt.point(-1, -1)
        onPressed: function(mouse) { root.takeOver("pointer"); mouse.accepted = false }
    }

    // ── the picture: its pixels are the scene's, laid so that the door
    // fills the screen as the lock does; on a screen far wider (or taller)
    // than the picture it is fitted so as to keep the door and its slot ──
    readonly property real picW: back.sourceSize.width > 0 ? back.sourceSize.width : 2560
    readonly property real picH: back.sourceSize.height > 0 ? back.sourceSize.height : 1440
    readonly property real kCrop: Math.max(width / picW, height / picH)
    // no more than a quarter of the height cropped away, nor two fifths of
    // the width; beyond that the picture is fitted, its edges feathered
    // and never so far that the door's leaf, its slot, the key or what is
    // printed under the plate leaves the screen (a portrait screen, say)
    function far(a, b) { return Math.max(Math.abs(Number(a) - 0.5), Math.abs(Number(b) - 0.5)) }
    readonly property real keepX: 0.02 + Math.max(far(config.slotX, Number(config.slotX) + Number(config.slotW)),
        scene.layered ? far(config.leafX, Number(config.leafX) + Number(config.leafW)) : 0,
        scene.layered ? far(config.keyX, Number(config.keyX) + Number(config.keyS) * picH / picW) : 0)
    readonly property real keepY: 0.02 + Math.max(far(config.slotY, Number(config.slotY) + 2.4 * Number(config.slotH)),
        scene.layered ? far(config.keyY, Number(config.keyY) + Number(config.keyS)) : 0)
    readonly property real k: Math.min(kCrop, height / (0.75 * picH), width / (0.60 * picW),
        width / (2 * keepX * picW), height / (2 * keepY * picH))
    readonly property bool fitted: k < kCrop - 1e-6

    Item {
        id: scene
        width: root.picW; height: root.picH
        x: (root.width - width * root.k) / 2
        y: (root.height - height * root.k) / 2
        transformOrigin: Item.TopLeft
        scale: root.k

        // fractions of the picture, in its pixels
        function px(f) { return Number(f) * width }
        function py(f) { return Number(f) * height }
        readonly property bool layered: config.leafW !== undefined && Number(config.leafW) > 0

        // the eye: leaning in to the key, and back out (the scale about the
        // lock; one move, its own curve)
        Item {
            id: eye
            anchors.fill: parent
            property real lean: 0.0
            transform: Scale {
                origin.x: scene.px(Number(config.slotX) + Number(config.slotW) * 0.80)
                origin.y: scene.py(Number(config.slotY) + Number(config.slotH) * 0.50)
                xScale: 1.0 + 0.07 * eye.lean
                yScale: 1.0 + 0.07 * eye.lean
            }

            Image {
                id: back
                anchors.fill: parent
                source: "assets/door.png"
                smooth: true
            }

            // the opening: the room, the leaf going into the wall, the noren
            Item {
                id: opening
                visible: scene.layered
                x: scene.px(config.leafX); y: scene.py(config.leafY)
                width: scene.px(config.leafW); height: scene.py(config.leafH)
                property real open: 0.0     // 0 shut, 1 in the wall

                Image {
                    id: room
                    anchors.fill: parent
                    source: scene.layered ? "assets/room.png" : ""
                    smooth: true
                    visible: opening.open > 0.0
                }
                // the room's light is lit for whoever comes in: dark behind
                // the door, warm by the time it is open
                Rectangle {
                    anchors.fill: parent
                    color: "#0A0604"
                    visible: room.visible
                    opacity: 0.62 * (1.0 - roomLight.v)
                    QtObject { id: roomLight; property real v: 0.0 }
                }
                // the leaf, clipped where the wall begins
                Item {
                    id: leafClip
                    x: scene.px(config.wallX) - opening.x
                    width: opening.width - x
                    height: opening.height
                    clip: opening.open > 0.0
                    Item {
                        id: leaf
                        x: -leafClip.x - opening.open * scene.px(config.slide)
                        width: opening.width; height: opening.height
                        Image {
                            anchors.fill: parent
                            source: scene.layered ? "assets/leaf.png" : ""
                            smooth: true
                        }
                        // the key, in the lock over the knob
                        Item {
                            id: keyHole
                            visible: scene.layered && Number(config.keyN) > 1
                            readonly property real s: scene.py(config.keyS)
                            readonly property int n: Math.max(1, Number(config.keyN))
                            property real turn: 0.0
                            x: scene.px(config.keyX) - opening.x
                            y: scene.py(config.keyY) - opening.y
                            width: s; height: s
                            clip: true
                            Image {
                                source: keyHole.visible ? "assets/key.png" : ""
                                smooth: false
                                x: -Math.round(Math.max(0, Math.min(1, keyHole.turn)) * (keyHole.n - 1)) * keyHole.s
                                width: keyHole.s * keyHole.n; height: keyHole.s
                            }
                        }
                        Slot {
                            id: slot
                            x: scene.px(config.slotX) - opening.x
                            y: scene.py(config.slotY) - opening.y
                            width: scene.px(config.slotW); height: scene.py(config.slotH)
                        }
                    }
                }
                Image {
                    anchors.fill: parent
                    source: scene.layered ? "assets/front.png" : ""
                    smooth: true
                }
            }

            // without the parts (a door.png from before the door slid), the
            // slot on the picture as it is
            Loader {
                id: fallbackSlot
                active: !scene.layered
                x: scene.px(config.slotX); y: scene.py(config.slotY)
                width: scene.px(config.slotW); height: scene.py(config.slotH)
                sourceComponent: Slot { anchors.fill: parent }
            }

            // the weather over all of it, where it falls
            Image {
                anchors.fill: parent
                source: scene.layered ? "assets/weather.png" : ""
                smooth: true
            }
        }
    }

    // where the picture is fitted, its edges go into the dark
    component Feather: Rectangle {
        property bool flip: false
        visible: root.fitted
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: flip ? "transparent" : root.color }
            GradientStop { position: 1.0; color: flip ? root.color : "transparent" }
        }
    }
    Feather {   // left and right, on a screen wider than the picture
        x: scene.x - 1; y: 0; height: root.height
        width: Math.max(0, root.width - scene.width * root.k) > 0 ? scene.width * root.k * 0.12 : 0
    }
    Feather {
        flip: true
        x: scene.x + scene.width * root.k - width + 1; y: 0; height: root.height
        width: Math.max(0, root.width - scene.width * root.k) > 0 ? scene.width * root.k * 0.12 : 0
    }
    Rectangle {   // top and bottom, on one taller
        visible: root.fitted && root.height > scene.height * root.k
        width: root.width; y: scene.y + scene.height * root.k - height + 1
        height: scene.height * root.k * 0.12
        gradient: Gradient {
            GradientStop { position: 0.0; color: "transparent" }
            GradientStop { position: 1.0; color: root.color }
        }
    }
    Rectangle {
        visible: root.fitted && root.height > scene.height * root.k
        width: root.width; y: scene.y - 1
        height: scene.height * root.k * 0.12
        gradient: Gradient {
            GradientStop { position: 0.0; color: root.color }
            GradientStop { position: 1.0; color: "transparent" }
        }
    }

    // the field itself, where the keys go: never seen
    TextInput {
        id: pw
        x: -100; y: -100; width: 1; height: 1
        echoMode: TextInput.Password
        color: "transparent"
        cursorVisible: false
        selectionColor: "transparent"
        selectedTextColor: "transparent"
        inputMethodHints: Qt.ImhHiddenText | Qt.ImhSensitiveData | Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
        focus: root.isActive
        enabled: root.isActive
        readOnly: root.busy
        maximumLength: 512
        onTextChanged: {
            if (root.isActive) config.dojoText = text
            if (text.length && root.state_ === "failed") root.setState("")
        }
        onAccepted: root.doLogin()
        Keys.onEscapePressed: root.escapePressed()
    }
    // letters in, with what an input method is still composing: this
    // window's while the keys are here, and every screen's lamps show them
    readonly property int localTyped: pw.length + pw.preeditText.length
    onLocalTypedChanged: if (isActive) config.dojoTyped = localTyped
    readonly property int typed: Number(config.dojoTyped || 0)

    // ── the slot on the brass plate: its glass, its fourteen lamps (drawn
    // on the door; lit here), the caret, and the word when it is wrong ──
    component Slot: Item {
        id: sl
        // the plate's slot is 0.423 m of the door: its lamps from 9.5 mm in,
        // fourteen at 28.86 mm, 5.2 mm across (desk_draw_lock's own sums)
        readonly property int lamps: 14
        readonly property real pitch: width * 0.068220
        readonly property real r: width * 0.012293
        function lampX(i) { return width * (0.022459 + 0.068220 * (i + 0.5)) }
        // past thirteen the row moves along: how far it has still to go
        property real shift: 0.0
        property int lastTyped: 0
        readonly property int lit: Math.min(root.typed, lamps - 1)
        Connections {
            target: root
            function onTypedChanged() {
                var n = root.typed
                if (n === sl.lastTyped + 1 && n >= sl.lamps) {
                    // one more past the end: the row comes back one lamp
                    // along (as far as two, typing fast), and moves on
                    sl.shift = Math.min(sl.shift + sl.pitch, 2 * sl.pitch)
                    shiftAnim.restart()
                } else if (n < sl.lamps) {
                    sl.shift = 0
                    shiftAnim.stop()
                }
                sl.lastTyped = n
                lights.requestPaint()
                // held lit while letters come, blinking again after
                caret.opacity = 1.0
                if (caret.visible) caretBlink.restart()
            }
        }
        NumberAnimation {
            id: shiftAnim
            target: sl; property: "shift"; to: 0
            duration: root.ms(0.14); easing.type: Easing.OutCubic
        }
        onShiftChanged: lights.requestPaint()

        // the shake, as the lock shakes it: sin(40f)(1 - f), 3 mm at most
        property real failT: 1.0
        NumberAnimation {
            id: shake
            target: sl; property: "failT"; from: 0; to: 1
            duration: root.ms(0.55); easing.type: Easing.Linear
        }
        readonly property real shakeX: Math.sin(failT * 40.0) * (1.0 - failT) * width * 0.0095

        Item {
            id: glass
            width: sl.width; height: sl.height
            clip: true   // (the glass only: what is printed under the plate is outside it)
            x: sl.shakeX

            // the lamps
            Canvas {
                id: lights
                anchors.fill: parent
                renderStrategy: Canvas.Cooperative
                property real sweep: 0.0
                visible: root.state_ !== "failed"
                onPaint: {
                    var c = getContext("2d")
                    c.reset()
                    var n = root.typed, cy = height * 0.5, r = sl.r
                    var checking = root.state_ === "checking"
                    var lit = Math.min(n, sl.lamps - 1), first = 0
                    if (n >= sl.lamps && sl.shift > 0)
                        first = -Math.ceil(sl.shift / sl.pitch - 1e-6)
                    var a0 = Qt.lighter(root.amber, 1.55), a1 = root.amber
                    for (let i = first; i < sl.lamps; i++) {
                        let x = sl.lampX(i) + (n >= sl.lamps ? sl.shift : 0)
                        let a = 0
                        if (checking) {
                            let d = Math.abs(i - lights.sweep * sl.lamps)
                            a = (i < lit ? 0.45 : 0.10) + 0.55 * Math.exp(-d * d * 0.5)
                        } else if (i < lit || (n >= sl.lamps && i === lit && sl.shift > 0)) {
                            a = 1.0
                        }
                        if (a <= 0.01) continue
                        let g = c.createRadialGradient(x, cy, 0, x, cy, r * 2.8)
                        g.addColorStop(0.0, Qt.rgba(a0.r, a0.g, a0.b, a))
                        g.addColorStop(0.30, Qt.rgba(a1.r, a1.g, a1.b, 0.95 * a))
                        g.addColorStop(1.0, Qt.rgba(a1.r * 0.9, a1.g * 0.7, a1.b * 0.5, 0))
                        c.fillStyle = g
                        c.beginPath()
                        c.arc(x, cy, r * 2.8, 0, 2 * Math.PI)
                        c.fill()
                    }
                }
            }
            // the checking light running along the slot
            NumberAnimation {
                target: lights; property: "sweep"
                running: root.state_ === "checking"
                from: 0; to: 1; loops: Animation.Infinite
                duration: root.ms(0.625)
            }
            Connections {
                target: lights
                function onSweepChanged() { lights.requestPaint() }
            }
            Connections {
                target: root
                function onState_Changed() { lights.requestPaint() }
            }

            // the plate's lip, at the left: the lamps that move on go under it
            Rectangle {
                visible: root.typed >= sl.lamps
                width: sl.pitch * 0.9; height: parent.height
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: Qt.rgba(0.04, 0.025, 0.015, 0.92) }
                    GradientStop { position: 1.0; color: Qt.rgba(0.04, 0.025, 0.015, 0.0) }
                }
                // and the light of the ones gone under it, warm at its edge
                Rectangle {
                    width: sl.pitch * 0.32; height: parent.height * 0.56
                    anchors.verticalCenter: parent.verticalCenter
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.0; color: Qt.rgba(root.amber.r, root.amber.g, root.amber.b, 0.42) }
                        GradientStop { position: 1.0; color: Qt.rgba(root.amber.r, root.amber.g, root.amber.b, 0.0) }
                    }
                }
            }

            // the caret, just before the next lamp (the lock's own place)
            Item {
                id: caret
                // (not while the row moves along: it comes back where it settles)
                visible: root.state_ === "" && root.isActive && pw.activeFocus && sl.shift < 0.5
                readonly property real at: root.typed === 0 ? sl.width * 0.027187
                    : sl.lampX(sl.lit) - sl.r - sl.width * 0.002837
                x: at - width / 2
                width: sl.width * 0.0189; height: sl.height * 0.686
                anchors.verticalCenter: parent.verticalCenter
                Rectangle {
                    anchors.fill: parent
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.0; color: Qt.rgba(root.amber.r, root.amber.g * 0.9, root.amber.b * 0.7, 0.0) }
                        GradientStop { position: 0.5; color: Qt.rgba(root.amber.r, Math.min(1, root.amber.g * 1.15), Math.min(1, root.amber.b * 1.4), 0.95) }
                        GradientStop { position: 1.0; color: Qt.rgba(root.amber.r, root.amber.g * 0.9, root.amber.b * 0.7, 0.0) }
                    }
                }
                Rectangle {
                    anchors.centerIn: parent
                    width: Math.max(1, sl.width * 0.0028); height: parent.height * 0.89
                    color: Qt.lighter(root.amber, 1.6)
                    opacity: 0.95
                }
                SequentialAnimation on opacity {
                    id: caretBlink
                    running: caret.visible
                    loops: Animation.Infinite
                    PauseAnimation { duration: 480 }
                    NumberAnimation { to: 0.12; duration: 110; easing.type: Easing.OutCubic }
                    PauseAnimation { duration: 380 }
                    NumberAnimation { to: 1.0; duration: 90; easing.type: Easing.OutCubic }
                }
            }

            // told no: the glass red, and the word, fitted to the slot (or
            // no answer, or nothing to start: the word on the dark glass)
            Rectangle {
                anchors.fill: parent
                visible: root.state_ === "failed"
                color: root.plateRed ? root.lacquerRed : "#0B0807"
                opacity: failWord.opacity * (root.plateRed ? 0.85 : 0.92)
            }
            Text {
                id: failWord
                visible: root.state_ === "failed"
                anchors.centerIn: parent
                width: parent.width * 0.90; height: parent.height * 0.70
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
                text: root.plateWord
                color: root.plateRed ? "#F4D9B0" : root.paper
                font.family: root.serif
                font.pixelSize: parent.height * 0.46
                fontSizeMode: Text.Fit
                minimumPixelSize: 4
                // as the lock fades it: whole, then gone at the end
                opacity: 1.0
                NumberAnimation on opacity {
                    id: failFade
                    running: false
                    from: 1; to: 0
                    duration: root.ms(root.plateRed ? 1.6 : 3.2); easing.type: Easing.InQuart
                    onFinished: if (root.state_ === "failed") root.setState("")
                }
            }
        }
        function told(red) { failFade.restart(); if (red) shake.restart() }

        // under the plate, in the board's print: Caps Lock, or that the
        // key is still being tried when the answer is long in coming
        Text {
            anchors { top: parent.bottom; topMargin: parent.height * 0.42; horizontalCenter: parent.horizontalCenter }
            visible: (root.stillChecking
                || (!root.busy && (keyboard.capsLock || root.testArg("caps", "") === "1")))
            text: root.stillChecking ? "確かめています · Still checking…" : "Caps Lock"
            color: root.paper; opacity: 0.85
            style: Text.Raised; styleColor: "#1A0E06"
            font.family: root.serif; font.pixelSize: parent.height * 0.34
        }
    }

    // ── the hour, top left, small ──
    Column {
        anchors { left: parent.left; top: parent.top; leftMargin: 54; topMargin: 42 }
        spacing: 2
        Text {
            id: clock
            text: Qt.formatDateTime(new Date(), "HH:mm")
            color: root.paper; opacity: 0.88
            font.family: root.serif; font.pixelSize: 44
        }
        Text {
            id: dateT
            text: Qt.formatDateTime(new Date(), "dddd, d MMMM")
            color: root.paper; opacity: 0.55
            font.family: root.serif; font.pixelSize: 15
        }
    }
    Timer {
        interval: 1000; running: true; repeat: true
        onTriggered: {
            clock.text = Qt.formatDateTime(new Date(), "HH:mm")
            dateT.text = Qt.formatDateTime(new Date(), "dddd, d MMMM")
        }
    }

    // ── wooden tags along the foot: the session, and the power ──
    component Tag: Rectangle {
        id: tag
        property string label: ""
        signal pressed(var mouse)
        height: 34; radius: 3
        width: tagText.implicitWidth + 30
        color: tma.containsMouse ? "#3B2414" : "#22150C"
        border.width: 1; border.color: "#5A3A1E"
        Behavior on color { ColorAnimation { duration: 140 } }
        Text {
            id: tagText
            anchors.centerIn: parent
            text: tag.label
            color: root.paper; font.family: root.serif; font.pixelSize: 14
        }
        MouseArea {
            id: tma
            anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            onClicked: function(mouse) { root.takeOver("pointer"); tag.pressed(mouse) }
        }
    }

    Tag {
        anchors { left: parent.left; bottom: parent.bottom; leftMargin: 54; bottomMargin: 40 }
        label: (root.sessionNames[root.sessionIndex] || "DEsk") + "  ›"
        onPressed: function(mouse) {
            var n = Math.max(1, sessionModel.rowCount())
            config.dojoSession = (root.sessionIndex + (mouse.button === Qt.RightButton ? n - 1 : 1)) % n
        }
    }

    Row {
        anchors { right: parent.right; bottom: parent.bottom; rightMargin: 54; bottomMargin: 40 }
        spacing: 10
        Tag { label: "寝 · Sleep"; visible: sddm.canSuspend; onPressed: if (!root.testMode) sddm.suspend() }
        Tag { label: "再 · Restart"; onPressed: if (!root.testMode) sddm.reboot() }
        Tag { label: "終 · Shut down"; onPressed: if (!root.testMode) sddm.powerOff() }
    }

    // ── the door's moves (desk.h's DESK_LOCK_*: lean 0.45 s with the key
    // tried from 0.34 s for 0.22 s; let in, the key round in 0.32 s and the
    // door in -- here all of it in 0.9 s, the window has to go) ──
    ParallelAnimation {
        id: leanIn
        NumberAnimation { target: eye; property: "lean"; to: 1.0; duration: root.ms(0.45); easing.type: Easing.InOutCubic }
        SequentialAnimation {
            PauseAnimation { duration: root.ms(0.34) }
            NumberAnimation { target: keyHole; property: "turn"; to: 0.10; duration: root.ms(0.22); easing.type: Easing.InOutQuad }
        }
    }
    ParallelAnimation {
        id: letIn
        NumberAnimation { target: keyHole; property: "turn"; to: 1.0; duration: root.ms(0.26); easing.type: Easing.InOutQuad }
        SequentialAnimation {
            PauseAnimation { duration: root.ms(0.12) }
            NumberAnimation { target: eye; property: "lean"; to: 0.0; duration: root.ms(0.62); easing.type: Easing.InOutCubic }
        }
        SequentialAnimation {
            PauseAnimation { duration: root.ms(0.22) }
            NumberAnimation { target: opening; property: "open"; to: 1.0; duration: root.ms(0.64); easing.type: Easing.InOutCubic }
        }
        SequentialAnimation {
            PauseAnimation { duration: root.ms(0.30) }
            NumberAnimation { target: roomLight; property: "v"; to: 1.0; duration: root.ms(0.56); easing.type: Easing.OutQuad }
        }
        onFinished: root.leave()
    }
    ParallelAnimation {
        id: toldNo
        NumberAnimation { target: keyHole; property: "turn"; to: 0.0; duration: root.ms(0.22); easing.type: Easing.InOutQuad }
        NumberAnimation { target: eye; property: "lean"; to: 0.0; duration: root.ms(0.72); easing.type: Easing.InOutCubic }
    }

    // what the plate says when it is not the slot: the word, and whether red
    readonly property string plateWord: config.dojoWord !== undefined ? String(config.dojoWord) : "違います · That is not it"
    readonly property bool plateRed: config.dojoRed === undefined || config.dojoRed === true
    // (written in one window, heard in all: told no is a count, so twice
    // the same word is told twice)
    function say(word, red) {
        config.dojoText = ""
        config.dojoTyped = 0
        config.dojoWord = word
        config.dojoRed = red
        setState("failed")
        config.dojoTold = Number(config.dojoTold || 0) + 1
    }
    readonly property int toldCount: Number(config.dojoTold || 0)
    onToldCountChanged: {
        stillTimer.stop()
        giveUp.stop()
        leanIn.stop()
        toldNo.restart()
        pw.text = ""
        slotFor().told(plateRed)
        if (isActive) pw.forceActiveFocus()
    }
    // every screen's door does what the one door does
    property bool opened: false
    onState_Changed: {
        if (state_ === "checking") {
            toldNo.stop()
            leanIn.restart()
            stillTimer.restart()
            giveUp.restart()
        } else if (state_ === "opening" && !opened) {
            opened = true
            stillTimer.stop()
            giveUp.stop()
            leanIn.stop()
            letIn.restart()
            letGo.restart()
        }
    }

    function doLogin() {
        if (busy || !isActive) return
        // a session to start, or SDDM drops the login without a word
        var n = sessionModel.rowCount()
        if (n < 1 || sessionIndex < 0 || sessionIndex >= n || testArg("noSession", "") === "1") {
            say("始める場所がありません · No session to start", false)
            return
        }
        config.dojoSince = Date.now()
        setState("checking")
        var answer = testArg("say", "")
        if (testMode) {
            if (answer !== "") testAnswer.restart()
            return
        }
        sddm.login(root.who, pw.text, root.sessionIndex)
    }

    // let in: hold the window open while the door goes, then let it close
    property bool leaving: false
    function leave() {
        leaving = true
        if (root.Window.window) root.Window.window.close()
    }
    Connections {
        target: root.Window.window
        ignoreUnknownSignals: true
        function onClosing(close) {
            if (root.leaving) return
            close.accepted = false
            root.openDoor()
        }
    }
    function openDoor() { if (state_ !== "opening") setState("opening") }
    // whatever else, each window goes within a second and a half of the door
    Timer { id: letGo; interval: root.ms(1.5); onTriggered: root.leave() }

    Connections {
        target: sddm
        function onLoginSucceeded() { root.openDoor() }
        function onLoginFailed() {
            // only while a login is out: a "no" that comes after the slot
            // was given back must not wipe what is being typed now
            if (root.state_ !== "checking") return
            root.say("違います · That is not it", true)
        }
    }
    function slotFor() { return scene.layered ? slot : fallbackSlot.item }
    // the slot stays locked until the daemon answers (one login at a time:
    // Return again does nothing while one is out); when the answer is long
    // in coming, it says so under the plate. SDDM can drop a login without
    // a word (one already under way, a PAM helper still going after the
    // last, a session it cannot start), so after 30 s -- or on Escape once
    // it has waited 3 s -- the slot is given back, saying so; sending again
    // is harmless (SDDM turns down a second while one is running)
    readonly property double pendingSince: Number(config.dojoSince || 0)
    function unanswered() {
        if (state_ !== "checking") return
        say("答えがありません · No answer — try again", false)
    }
    function escapePressed() {
        if (state_ === "checking") {
            if (Date.now() - pendingSince >= 3000) unanswered()
        } else if (!busy) {
            pw.text = ""
        }
    }
    Timer {
        id: giveUp
        interval: Number(root.testArg("giveUp", 30000))
        onTriggered: root.unanswered()
    }
    readonly property bool stillChecking: state_ === "checking" && stillTimer.long
    Timer {
        id: stillTimer; interval: root.ms(1.6)
        property bool long: false
        onRunningChanged: if (running) long = false
        onTriggered: long = true
    }

    // test mode's daemon, and its keys
    Timer {
        id: testAnswer; interval: root.ms(0.4)
        onTriggered: {
            if (root.testArg("say", "") === "ok") sddm.loginSucceeded()
            else sddm.loginFailed()
        }
    }
    Timer {
        interval: Number(root.testArg("grow", 0))
        running: interval > 0; repeat: true
        onTriggered: if (!root.busy && root.isActive) pw.insert(pw.length, "x")
    }
    Timer {
        interval: Number(root.testArg("escape", 0))
        running: interval > 0
        onTriggered: root.escapePressed()
    }
    Timer {
        interval: Number(root.testArg("lateNo", 0))
        running: interval > 0
        onTriggered: sddm.loginFailed()
    }
    Timer {
        id: testEnter
        interval: Number(root.testArg("enter", 0))
        running: interval > 0
        onTriggered: root.doLogin()
    }

    // test mode's pointer: onto screen N at MS ms ("N@MS ...")
    property var pointerSteps: []
    Timer {
        id: pointerTimer
        property int at: 0
        onTriggered: {
            var st = root.pointerSteps.shift()
            var s = root.allScreens(), name = st.screen
            if (/^[0-9]+$/.test(name) && Number(name) < s.length) name = s[Number(name)].name
            if (name === root.me) {
                root.lastPointer = Qt.point(-1, -1)   // (a fresh enter)
                if (st.kind === "map") {
                    // a window mapped under a still pointer: one enter, no motion
                    root.pointerAt(10, 10)
                    root.pointerAt(10, 10)
                } else if (st.kind === "focus") {
                    // (focus given again, as a FocusIn each time)
                    if (String(config.dojoFakeFocus || "") === root.me) Qt.callLater(root.focusCheck)
                    config.dojoFakeFocus = root.me
                } else {
                    root.pointerAt(10, 10); root.pointerAt(40, 30)
                }
            }
            root.nextPointer()
        }
    }
    function nextPointer() {
        if (pointerSteps.length === 0) return
        pointerTimer.interval = Math.max(1, pointerSteps[0].at - pointerTimer.at)
        pointerTimer.at = pointerSteps[0].at
        pointerTimer.restart()
    }

    // (after the screen's name has come from SDDM's screenModel)
    Component.onCompleted: Qt.callLater(begin)
    function begin() {
        // the first window up says where the keys go to start with
        if (config.dojoActive === undefined || config.dojoActive === "") config.dojoActive = startName()
        var n = Number(testArg("type", 0))
        if (n > 0 && config.dojoText === undefined) {
            config.dojoText = "x".repeat(Math.min(n, 512))
            config.dojoTyped = Math.min(n, 512)
        }
        if (isActive) syncIn()
        var steps = []
        var kinds = { pointer: "move", mapUnder: "map", focus: "focus" }
        for (var k in kinds) {
            String(testArg(k, "")).split(/[ ,]+/).forEach(function(t) {
                if (t === "") return
                var p = t.split("@")
                steps.push({ screen: p[0], at: p.length > 1 ? Number(p[1]) : 1000, kind: kinds[k] })
            })
        }
        pointerSteps = steps.sort(function(a, b) { return a.at - b.at })
        nextPointer()
        console.log("dojo: window for " + me + " " + rectOf(screenOf(me)) + (isActive ? ", the keys here" : ""))
    }
}
