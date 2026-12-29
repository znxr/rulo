const canvas = document.querySelector("canvas"), pen = canvas.getContext("2d", { alpha: false }), box = document.querySelector("textarea"), wait = document.getElementById("wait")
const touch = matchMedia("(hover: none) and (pointer: coarse)").matches, view = visualViewport, blank = "\n".repeat(8)
const mac = /Mac|iPhone|iPad/.test(navigator.platform), coming = new Map, requests = new Map, calls = new Map
const mods = e => +e.shiftKey | (mac ? e.metaKey : e.ctrlKey) << 2 | e.altKey << 3
const types = [{ description: "Spreadsheets", accept: { "text/csv": [".csv", ".tsv", ".tab", ".txt"], "application/vnd.openxmlformats-officedocument.spreadsheetml.sheet": [".xlsx"], "application/vnd.oasis.opendocument.spreadsheet": [".ods"] } }]
let wanted = false, typed = blank, live = false, dirty = false, copied = "", mouse = [0, 0], size = [0, 0], nextCall = 0, book = {}, made, me = crypto.randomUUID(), drafted = false, list = [], chain = Promise.resolve()

const heap = () => new Uint8Array(wasmMemory.buffer)
const text = s => stringToNewUTF8(s)
const send = (type, detail = 0, x = mouse[0], y = mouse[1], state = 0, key = 0, count = 3) => live && Module._web_event(type, detail, x, y, state, key, count)
const measure = () => { size = [Math.round(canvas.clientWidth * devicePixelRatio), Math.round(canvas.clientHeight * devicePixelRatio)] }
const db = new Promise((done, fail) => {
  const open = indexedDB.open("rulo", 1)
  open.onupgradeneeded = () => open.result.createObjectStore("books", { keyPath: "id" })
  open.onsuccess = () => done(open.result)
  open.onerror = () => fail(open.error)
})
db.catch(() => {})
const table = async (how, value) => {
  const ask = (await db).transaction("books", "readwrite").objectStore("books")[how](value)
  return new Promise((done, fail) => { ask.onsuccess = () => done(ask.result); ask.onerror = () => fail(ask.error) })
}
const copies = () => navigator.storage.getDirectory()
const later = job => chain = chain.then(job).catch(e => console.warn("Rulo could not keep a local copy:", e))
const hold = id => new Promise(done => navigator.locks.request(id, { ifAvailable: true }, lock => (done(!!lock), lock && new Promise(() => {}))))
const forget = async id => {
  await table("delete", id)
  await (await copies()).removeEntry(id).catch(() => {})
}
const refresh = async offer => {
  const held = new Set((await navigator.locks.query()).held.map(l => l.name)), all = (await table("getAll")).sort((a, b) => b.time - a.time), books = all.filter(b => !b.draft)
  for (const b of books.slice(8)) await forget(b.id)
  list = [...all.filter(b => b.draft && !held.has(b.id)), ...books.slice(0, 8)]
  Module._web_recent(text(list.map(b => `${b.id}\t${b.name.replace(/\s/g, " ") || "Untitled"}\t${b.draft ? "Unsaved" : ""}\n`).join("")), !!(offer && list[0]?.draft))
}
const remember = async (b, data) => {
  if (!b.id) for (const old of await table("getAll")) if (!old.draft && (b.handle ? old.handle && await b.handle.isSameEntry(old.handle) : !old.handle && old.name === b.name)) b.id = old.id
  b.id ??= crypto.randomUUID()
  if (data) {
    const out = await (await (await copies()).getFileHandle(b.id, { create: true })).createWritable()
    await out.write(data)
    await out.close()
  }
  await table("put", { id: b.id, name: b.name, handle: b.handle, draft: b.draft, kind: b.kind, time: Date.now() })
  await refresh()
}
const drop = () => {
  if (!drafted) return
  drafted = false
  const id = me
  later(async () => { await forget(id); await refresh() })
}
const receive = async (file, handle, dropped, draft, granted) => {
  const data = new Uint8Array(await file.arrayBuffer()), at = _malloc(data.length + 1) >>> 0
  if (!at) return
  heap().set(data, at)
  coming.set(++nextCall, draft ? { name: draft.name, handle, draft: draft.id } : { name: file.name, handle, granted, file: handle ? null : file })
  Module._web_file(text(draft ? draft.kind : file.name), at, data.length, nextCall, dropped | (draft ? draft.kind.startsWith("lossy") ? 6 : 2 : 0), text(draft?.name ?? ""))
}
const download = (name, data) => {
  const a = document.createElement("a")
  a.href = URL.createObjectURL(new Blob([data]))
  a.download = name
  a.click()
  setTimeout(() => URL.revokeObjectURL(a.href), 60000)
}
const write = async (path, data) => {
  const name = path.slice(7), to = name === book.name ? book : { name }
  if (!to.handle && window.showSaveFilePicker) to.handle = await showSaveFilePicker({ suggestedName: name })
  if (to.handle) {
    if (!to.granted && await to.handle.requestPermission({ mode: "readwrite" }) !== "granted") throw 0
    to.granted = true
    const out = await to.handle.createWritable()
    await out.write(data)
    await out.close()
  } else {
    if (!navigator.userActivation?.isActive) throw 0
    download(name, data)
  }
  made = to
  navigator.storage.persist?.()
  later(() => remember(to, to.handle ? null : data))
}
const take = s => {
  if (s !== copied) send(29)
  Module._web_text(text(s))
}

const clean = () => { if (touch) box.value = typed = blank }
const memory = () => {
  for (let maximum = 65536; ; maximum /= 2) try { return new WebAssembly.Memory({ initial: 2048, maximum, shared: true }) } catch (e) { if (maximum <= 4096) throw e }
}

var Rulo = {
  mac, touch, grow: touch ? Math.min(1.15, Math.min(screen.width, screen.height) / 340) : 1,
  board(on) {
    wanted = !!on
    clean()
    wanted ? box.focus() : box.blur()
  },
  tools(json) {
    const list = JSON.parse(json), context = document.modelContext ?? navigator.modelContext
    const call = (name, args = {}) => new Promise((done, fail) => {
      calls.set(++nextCall, [done, fail])
      Module._web_call(nextCall, text(name), text(JSON.stringify(args)))
    })
    window.rulo = { tools: list, call }
    for (const tool of list) try {
      Promise.resolve(context?.registerTool?.({ ...tool, execute: async args => ({ content: [{ type: "text", text: await call(tool.name, args) }] }) })).catch(() => {})
    } catch {}
  },
  answer(id, s, ok) {
    const [done, fail] = calls.get(id)
    calls.delete(id)
    ok ? done(s) : fail(Error(s))
  },
  size() {
    measure()
    live = true
    wait.remove()
    if (!touch) box.focus()
    hold(me)
    later(() => refresh(true))
    return size[0] << 16 | size[1]
  },
  settings: () => Object.keys(localStorage).filter(k => k.startsWith("/config/")).map(k => k + "\x01" + localStorage[k] + "\x02").join(""),
  store(path, data, flag) {
    const end = ok => { const at = new Int32Array(wasmMemory.buffer, flag >>> 0, 1); Atomics.store(at, 0, ok ? 1 : 2); Atomics.notify(at, 0) }
    if (path.startsWith("/config/")) try { localStorage[path] = new TextDecoder().decode(data); return end(true) } catch { return end(false) }
    if (path.startsWith("/drafts/")) {
      const b = { id: me, name: book.name ?? "", handle: book.handle, draft: true, kind: path.slice(8) }
      drafted = true
      later(() => remember(b, data))
      return end(true)
    }
    write(path, data).then(() => end(true), () => end(false))
  },
  async pick() {
    if (window.showOpenFilePicker) {
      const [handle] = await showOpenFilePicker({ types }).catch(() => [])
      if (handle) receive(await handle.getFile(), handle, 0)
      return
    }
    const input = document.createElement("input")
    input.type = "file"
    input.accept = Object.values(types[0].accept).flat().join()
    input.onchange = () => receive(input.files[0], null, 0)
    input.click()
  },
  opened(id) {
    drop()
    book = coming.get(id)
    coming.clear()
    if (book.draft) { me = book.draft; drafted = true; delete book.draft; return }
    const b = book, file = b.file
    b.file = null
    later(() => remember(b, file))
  },
  async recall(id) {
    if (!id) return later(async () => { for (const b of await table("getAll")) if (!b.draft) await forget(b.id); await refresh() })
    const b = list.find(b => b.id === id)
    try {
      if (b.draft && !await hold(id)) return later(refresh)
      const own = b.draft || !b.handle
      if (!own && await b.handle.requestPermission({ mode: "readwrite" }) !== "granted") throw 0
      const file = await (own ? await (await copies()).getFileHandle(id) : b.handle).getFile()
      receive(new File([file], b.name), b.handle, 1, b.draft && b, !own)
    } catch (e) {
      if (e.name === "NotFoundError") later(async () => { await forget(id); await refresh() })
      send(125)
    }
  },
  bound: () => !!book.granted,
  title(s) {
    dirty = s.startsWith("* ")
    document.title = s.replace(/ - rulo$/, " - Rulo")
    const shown = s.replace(/^\* /, "").replace(/ - rulo$/, ""), name = shown === "Untitled" ? "" : shown
    if (name !== (book.name ?? "")) book = made?.name === name ? made : { name }
    if (!dirty) drop()
  },
  point(c) { canvas.style.cursor = ["default", "col-resize", "text"][c] },
  paint(at, w, h, y, rows) {
    at >>>= 0
    if (canvas.width !== w || canvas.height !== h) canvas.width = w, canvas.height = h
    pen.putImageData(new ImageData(new Uint8ClampedArray(heap().slice(at, at + w * rows * 4).buffer), w, rows), 0, y)
  },
  copy(s) { copied = s; navigator.clipboard.writeText(s).catch(() => {}) },
  paste() { navigator.clipboard.readText().then(s => { if (s) take(s); send(31) }, () => send(31)) },
  request(id, input) {
    const stop = new AbortController, headers = { "anthropic-dangerous-direct-browser-access": "true" }
    const value = s => JSON.parse(s.slice(s.indexOf(" = ") + 3))
    let url, body
    for (const line of input.split("\n")) {
      if (line.startsWith("url")) url = value(line)
      if (line.startsWith("data-raw")) body = value(line)
      if (line.startsWith("header")) { const h = value(line), i = h.indexOf(":"); headers[h.slice(0, i)] = h.slice(i + 1).trim() }
    }
    if (!headers["x-api-key"]) delete headers["anthropic-dangerous-direct-browser-access"]
    requests.set(id, stop)
    fetch(url, { method: "POST", headers, body, signal: stop.signal }).then(r => r.text()).catch(e => String(e)).then(s => { if (requests.delete(id)) Module._web_reply(id, text(s)) })
  },
  abort(id) { requests.get(id)?.abort(); requests.delete(id) }
}
var Module = { wasmMemory: crossOriginIsolated ? memory() : undefined, print: s => console.log(s), printErr: s => console.warn(s), onAbort: () => { document.body.append(wait); wait.textContent = "Rulo stopped. Reload the page." } }
if (!crossOriginIsolated) wait.textContent = "Rulo needs a newer browser."

const special = { Backspace: 0xff08, Tab: 0xff09, Enter: 0xff0d, Escape: 0xff1b, Home: 0xff50, ArrowLeft: 0xff51, ArrowUp: 0xff52, ArrowRight: 0xff53, ArrowDown: 0xff54, PageUp: 0xff55, PageDown: 0xff56, End: 0xff57, Delete: 0xffff, F1: 0xffbe, F2: 0xffbf, F3: 0xffc0 }
const ours = new Set([..."abcdfgijosuvxyz,=+-0"])
addEventListener("keydown", e => {
  if (e.isComposing || touch && e.key === "Backspace" && document.activeElement === box) return
  if (touch && live && e.key.length === 1) box.focus()
  const state = mods(e), ctrl = state & 4, alt = state & 8, shift = state & 1
  const press = (key, s = state) => { e.preventDefault(); send(2, 0, ...mouse, s, key) }
  const letter = e.code.startsWith("Key") ? e.code[3].toLowerCase() : ""
  if (alt && !ctrl && !e.metaKey && !e.ctrlKey) {
    if (letter === "n" || letter === "t") return press(letter.charCodeAt(), 4)
    if (e.key === "PageUp" || e.key === "PageDown") return press(special[e.key], 4)
    if (e.key.startsWith("Arrow") && !shift) return e.preventDefault()
  }
  if (special[e.key]) return press(special[e.key])
  if (!ctrl || alt) return
  const key = e.key.toLowerCase()
  if (key === "v" || (shift ? !(key === "s" || key === "l" || key === "z" || key === "+" || key === "=") : !ours.has(key))) return
  press(key.charCodeAt())
})
box.addEventListener("input", e => {
  if (touch) {
    const now = [...box.value], was = [...typed]
    let same = 0
    while (same < was.length && was[same] === now[same]) same++
    for (let i = same; i < was.length; i++) send(2, 0, ...mouse, 0, special.Backspace)
    for (const c of now.slice(same)) { const u = c.codePointAt(); send(2, 0, ...mouse, 0, c === "\n" ? special.Enter : u < 256 ? u : 0x1000000 | u) }
    typed = box.value
    if (!typed.startsWith("\n") || now.indexOf("\n", same) >= same && now.length > same) clean()
    return
  }
  if (e.isComposing) return
  for (const c of box.value) { const u = c.codePointAt(); send(2, 0, ...mouse, 0, u < 256 ? u : 0x1000000 | u) }
  box.value = ""
})
box.addEventListener("compositionend", () => touch || box.dispatchEvent(new InputEvent("input")))
box.addEventListener("paste", e => {
  e.preventDefault()
  const s = e.clipboardData.getData("text/plain")
  if (s && live) take(s), send(2, 0, ...mouse, 4, 118)
})
addEventListener("focus", () => { if (!touch) box.focus(); if (live) later(() => refresh()) })
box.addEventListener("blur", () => touch || setTimeout(() => document.hasFocus() && box.focus()))

const spot = e => mouse = [Math.floor(e.clientX * devicePixelRatio), Math.floor(e.clientY * devicePixelRatio)]
canvas.addEventListener("pointerdown", e => {
  if (e.pointerType === "touch") return
  e.preventDefault()
  box.focus()
  if (e.button === 1) return
  canvas.setPointerCapture(e.pointerId)
  send(4, e.button + 1, ...spot(e), mods(e))
})
canvas.addEventListener("pointerup", e => e.pointerType !== "touch" && e.button !== 1 && send(5, e.button + 1, ...spot(e), mods(e)))
canvas.addEventListener("pointermove", e => e.pointerType !== "touch" && send(6, 0, ...spot(e), mods(e)))
canvas.addEventListener("contextmenu", e => e.preventDefault())

let finger, glide = 0, pace = 0, timer
const middle = t => [(t[0].clientX + t[1].clientX) / 2, (t[0].clientY + t[1].clientY) / 2, Math.hypot(t[0].clientX - t[1].clientX, t[0].clientY - t[1].clientY)]
const roll = (dx, dy, rest) => {
  const n = [dx, dy].map((d, i) => { rest[i] += d * devicePixelRatio; const whole = Math.trunc(rest[i]); rest[i] -= whole; return whole })
  if (n[0] || n[1]) send(120, 0, ...n)
}
const settle = () => {
  for (const end = performance.now() + 80; live && !Module._web_idle() && performance.now() < end;);
  clean()
}
canvas.addEventListener("mousedown", e => e.preventDefault())
canvas.addEventListener("click", () => { if (touch && wanted && view.height > innerHeight - 100) box.blur(), box.focus() })
canvas.addEventListener("touchstart", e => {
  const t = e.touches, caught = glide && pace > .15
  cancelAnimationFrame(glide)
  clearTimeout(timer)
  glide = 0
  if (t.length > 1) {
    if (finger?.mode === "drag") send(121, 1)
    finger = { mode: t.length === 2 ? "pinch" : "done", at: middle(t), rest: [0, 0] }
    return
  }
  const f = finger = { mode: "", from: [t[0].clientX, t[0].clientY], at: [t[0].clientX, t[0].clientY], rest: [0, 0], trail: [], caught }
  timer = setTimeout(() => {
    if (f !== finger || f.mode) return
    f.mode = "held"
    navigator.vibrate?.(10)
    send(4, 3, ...spot(t[0]))
  }, 450)
}, { passive: false })
canvas.addEventListener("touchmove", e => {
  e.preventDefault()
  const f = finger, t = e.touches
  if (f?.mode === "pinch" && t.length === 2) {
    const now = middle(t)
    send(122, 0, ...spot({ clientX: now[0], clientY: now[1] }), 0, Math.max(1, Math.round(now[2] / Math.max(1, f.at[2]) * 65536)))
    roll(f.at[0] - now[0], f.at[1] - now[1], f.rest)
    f.at = now
    return
  }
  if (!f || f.mode && f.mode !== "drag") return
  const { clientX: x, clientY: y } = t[0], dx = f.at[0] - x, dy = f.at[1] - y
  if (!f.mode) {
    if (Math.hypot(dx, dy) < 8) return
    clearTimeout(timer)
    f.mode = "drag"
    f.lock = Math.abs(dx) > 2 * Math.abs(dy) ? [1, 0] : Math.abs(dy) > 2 * Math.abs(dx) ? [0, 1] : [1, 1]
    send(121, 0, ...spot({ clientX: f.from[0], clientY: f.from[1] }))
  }
  f.at = [x, y]
  f.trail.push([e.timeStamp, x, y])
  send(6, 1, ...spot(t[0]))
  roll(dx * f.lock[0], dy * f.lock[1], f.rest)
}, { passive: false })
const lift = e => {
  const f = finger
  if (f?.mode) e.preventDefault()
  clearTimeout(timer)
  if (!f || f.mode === "pinch" || e.touches.length) {
    if (f?.mode === "pinch") send(122)
    finger = e.touches.length ? { mode: "done" } : null
    return
  }
  finger = null
  if (e.type === "touchcancel" && f.mode !== "drag") return
  if (!f.mode) {
    if (f.caught) return
    if (!touch) box.focus()
    send(4, 1, ...spot({ clientX: f.from[0], clientY: f.from[1] }))
    send(5, 1)
  }
  send(121, 1)
  if (f.mode !== "drag") return settle()
  const recent = f.trail.filter(p => e.timeStamp - p[0] < 100), a = recent[0], b = recent.at(-1)
  if (Module._web_held() || recent.length < 2 || b[0] - a[0] < 5) return
  const speed = [1, 2].map(i => (a[i] - b[i]) / (b[0] - a[0]) * f.lock[i - 1])
  if (Math.hypot(...speed) < .15) return
  let last = performance.now()
  const step = now => {
    const past = Math.max(0, now - last)
    last = now
    roll(speed[0] * past, speed[1] * past, f.rest)
    for (const i of [0, 1]) speed[i] *= Math.exp(-past / 325)
    pace = Math.hypot(...speed)
    glide = pace > .02 ? requestAnimationFrame(step) : 0
  }
  glide = requestAnimationFrame(step)
}
canvas.addEventListener("touchend", lift, { passive: false })
canvas.addEventListener("touchcancel", lift, { passive: false })
if (touch) {
  const place = () => { canvas.style.height = view.height + "px"; canvas.style.top = view.offsetTop + "px" }
  view.addEventListener("resize", place)
  view.addEventListener("scroll", place)
  place()
}
const rolled = [0, 0]
canvas.addEventListener("wheel", e => {
  e.preventDefault()
  for (const [i, d] of [e.deltaX, e.deltaY].entries()) {
    const unit = i ? e.ctrlKey ? 100 : 33 : 100
    rolled[i] += e.deltaMode ? d * 33 : d
    const n = Math.trunc(rolled[i] / unit)
    if (!n) continue
    rolled[i] -= n * unit
    send(4, i ? n > 0 ? 5 : 4 : n > 0 ? 7 : 6, ...spot(e), mods(e) | e.ctrlKey << 2, 0, Math.min(Math.abs(n), 60))
  }
}, { passive: false })

let ratio = devicePixelRatio
const watch = new ResizeObserver(([e]) => {
  const exact = e.devicePixelContentBoxSize?.[0]
  measure()
  if (exact && Math.abs(exact.inlineSize - size[0]) < 3) size = [exact.inlineSize, exact.blockSize]
  if (ratio !== devicePixelRatio) ratio = devicePixelRatio, send(127)
  send(22, 0, ...size)
})
try { watch.observe(canvas, { box: "device-pixel-content-box" }) } catch { watch.observe(canvas) }
addEventListener("dragover", e => e.preventDefault())
addEventListener("drop", async e => {
  e.preventDefault()
  const item = e.dataTransfer.items[0], file = item?.getAsFile(), handle = item?.getAsFileSystemHandle?.()
  if (file && live) receive(file, await handle, 1)
})
addEventListener("beforeunload", e => { if (dirty) e.preventDefault() })
