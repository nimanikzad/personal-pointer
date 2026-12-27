// One snapshot per request. Only compositor metadata goes back over the session bus.
const service = "local.nima.PersonalPointer";
const object = "/PersonalPointer/HintSnapshot";
const iface = "local.nima.PersonalPointer.HintSnapshot";

function rect(r) {
    return [r.x, r.y, r.width, r.height];
}

callDBus(service, object, iface, "Ticket", function(ticket) {
    if (!ticket || !workspace.activeScreen) {
        return;
    }
    const screen = workspace.activeScreen;
    const desktop = workspace.currentDesktop;
    const activity = workspace.currentActivity;
    const windows = [];
    const stack = workspace.stackingOrder;
    for (let i = 0; i < stack.length; ++i) {
        const w = stack[i];
        if (w.deleted || w.minimized || w.shaded || w.outline || w.dndIcon || w.opacity === 0) {
            continue;
        }
        if (desktop && w.desktops.length && !w.desktops.some(d => d.id === desktop.id)) {
            continue;
        }
        if (activity && w.activities.length && !w.activities.includes(activity)) {
            continue;
        }
        const f = w.frameGeometry;
        const s = screen.geometry;
        if (f.x >= s.x + s.width || f.y >= s.y + s.height || f.x + f.width <= s.x || f.y + f.height <= s.y) {
            continue;
        }
        windows.push({
            id: String(w.internalId),
            pid: w.pid,
            frame: rect(f),
            client: rect(w.clientGeometry),
            active: w.active,
            eligible: !w.excludeFromCapture && !w.interactiveMove && !w.interactiveResize
                && (w.normalWindow || w.dialog || w.utility || w.dock || w.desktopWindow || w.popupWindow)
        });
    }
    callDBus(service, object, iface, "Publish", ticket, JSON.stringify({
        output: screen.name,
        bounds: rect(screen.geometry),
        scale: screen.devicePixelRatio,
        desktop: desktop ? desktop.id : "",
        activity: activity,
        windows: windows
    }));
});
