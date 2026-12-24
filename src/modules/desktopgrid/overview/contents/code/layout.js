// SPDX-License-Identifier: GPL-3.0-or-later

// Where everything goes on the overview. Plain numbers only, no KWin types, so this can be tested on its own.

/// Split `items` into `rowCount` rows, in order, so that every row gets about the same total `weight`.
function splitRows(items, rowCount, weight) {
    const total = items.reduce((sum, item) => sum + weight(item), 0);
    const rows = Array.from({ length: rowCount }, () => []);
    let before = 0;
    for (const item of items) {
        const middle = before + weight(item) / 2;
        rows[Math.min(rowCount - 1, Math.floor(middle / total * rowCount))].push(item);
        before += weight(item);
    }
    return rows.filter(row => row.length > 0);
}

function aspect(win) {
    return Math.max(1, win.width) / Math.max(1, win.height);
}

/// Place windows, given as { id, width, height }, as large as possible inside a box without enlarging or
/// distorting any of them. `labelHeight` is kept free below each one.
function placeWindows(windows, box, gap, labelHeight) {
    let best = { area: -1, rects: {} };
    for (let count = 1; count <= windows.length; ++count) {
        const rows = splitRows(windows, count, aspect);
        const rowHeight = (box.height - gap * (rows.length - 1)) / rows.length - labelHeight;
        if (rowHeight <= 0) {
            break;
        }

        const placed = rows.map(row => {
            const sizes = row.map(win => {
                const scale = Math.min(1, rowHeight / Math.max(1, win.height));
                return { id: win.id, width: win.width * scale, height: win.height * scale };
            });
            const free = Math.max(1, box.width - gap * (row.length - 1));
            const shrink = Math.min(1, free / sizes.reduce((sum, size) => sum + size.width, 0));
            for (const size of sizes) {
                size.width *= shrink;
                size.height *= shrink;
            }
            return sizes;
        });

        const heights = placed.map(row => Math.max(...row.map(size => size.height)) + labelHeight);
        const rects = {};
        let area = 0;
        let y = box.y + (box.height - heights.reduce((sum, h) => sum + h, 0) - gap * (placed.length - 1)) / 2;
        placed.forEach((row, index) => {
            const width = row.reduce((sum, size) => sum + size.width, 0) + gap * (row.length - 1);
            let x = box.x + (box.width - width) / 2;
            for (const size of row) {
                const drop = (heights[index] - labelHeight - size.height) / 2;
                rects[size.id] = { x: x, y: y + drop, width: size.width, height: size.height };
                x += size.width + gap;
                area += size.width * size.height;
            }
            y += heights[index] + gap;
        });
        if (area > best.area) {
            best = { area: area, rects: rects };
        }
    }
    return best;
}

/// Place groups, given as { key, windows }, side by side and below each other. Groups with more windows get more room,
/// and empty ones a column of `emptyWidth`, just enough to drop a window on.
/// Returns { rects: by window id, frames: [{ key, x, y, width, height }] }; a frame surrounds a group and its name.
function placeGroups(groups, box, options) {
    const groupGap = options.gap;
    const isEmpty = group => group.windows.length === 0;
    const weight = group => isEmpty(group) ? 0.4
        : Math.max(1, group.windows.reduce((sum, win) => sum + aspect(win), 0));
    let best = { area: -1, rects: {}, frames: [] };
    for (let count = 1; count <= groups.length; ++count) {
        const rows = splitRows(groups, count, weight);
        const height = (box.height - groupGap * (rows.length - 1)) / rows.length;
        const result = { area: 0, rects: {}, frames: [] };
        rows.forEach((row, index) => {
            const free = box.width - groupGap * (row.length - 1);
            const filled = row.filter(group => !isEmpty(group));
            const total = filled.reduce((sum, group) => sum + weight(group), 0);
            const share = free / row.length;
            const emptyWidth = filled.length === 0 ? share : Math.min(options.emptyWidth, share);
            const filledWidth = free - emptyWidth * (row.length - filled.length);
            const y = box.y + index * (height + groupGap);
            let x = box.x;
            for (const group of row) {
                const width = isEmpty(group) ? emptyWidth : filledWidth * weight(group) / total;
                const inner = {
                    x: x + options.padding,
                    y: y + options.headerHeight,
                    width: width - options.padding * 2,
                    height: height - options.headerHeight - options.padding
                };
                const placed = placeWindows(group.windows, inner, options.gap, options.labelHeight);
                Object.assign(result.rects, placed.rects);
                result.frames.push({ key: group.key, x: x, y: y, width: width, height: height });
                result.area += Math.max(0, placed.area);
                x += width + groupGap;
            }
        });
        if (result.area > best.area) {
            best = result;
        }
    }
    return best;
}

/// The nearest window from `current` towards dx, dy (one of them is 0, the other 1 or -1), or `current` if there is
/// none. `order` lists the window ids that can be selected.
function neighbour(rects, order, current, dx, dy) {
    const from = rects[current];
    if (!from) {
        return order.length > 0 ? order[0] : "";
    }
    const middle = rect => ({ x: rect.x + rect.width / 2, y: rect.y + rect.height / 2 });
    const start = middle(from);
    let best = current;
    let bestDistance = Infinity;
    for (const id of order) {
        if (id === current || !rects[id]) {
            continue;
        }
        const end = middle(rects[id]);
        const along = (end.x - start.x) * dx + (end.y - start.y) * dy;
        const across = Math.abs((end.x - start.x) * dy) + Math.abs((end.y - start.y) * dx);
        // Drifting sideways costs more than going further, so that Right stays in its row.
        const distance = along + across * 3;
        if (along > 1 && distance < bestDistance) {
            best = id;
            bestDistance = distance;
        }
    }
    return best;
}

/// Whether every word of `query` appears in `text`.
function matches(text, query) {
    const haystack = text.toLowerCase();
    return query.toLowerCase().split(/\s+/).every(word => haystack.includes(word));
}

/// "org.kde.kwrite" -> "Kwrite", or "KWrite" if the window title ends that way
function appName(id, title) {
    const name = String(id).replace(/\.desktop$/, "").split(".").pop().replace(/[-_]+/g, " ").trim();
    const ending = String(title ?? "").split(/ [—–-] /).pop().trim();
    return ending.toLowerCase() === name.toLowerCase() ? ending : name.charAt(0).toUpperCase() + name.slice(1);
}
