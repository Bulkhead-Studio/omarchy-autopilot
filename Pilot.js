// Physical key translation for standard XKB layouts.
// Use independent word evidence before committing a reversible edit.
// The bundled table contains biased, quantized log likelihood ratios.
.pragma library
.import "Model.js" as Model
.import "Openings.js" as Openings
.import "Languages.js" as Languages

function map(text, inverse) {
    const from = inverse ? Model.us + "'" : Model.il + ","
    const to = inverse ? Model.il + "," : Model.us + "'"
    let result = ""
    for (let c of text) {
        const i = from.indexOf(c)
        result += i < 0 ? c : to[i]
    }
    return result
}

function score(word) {
    const n = Model.il.length + 1
    let context = 0, result = 0
    for (let c of word) {
        const index = Model.il.indexOf(c) + 1
        if (!index) return -Infinity
        const slot = context*n + index
        result += parseInt(Model.weights.slice(slot*2, slot*2+2), 16) - 127
        context = slot % (n*n)
    }
    return result/12
}

// An unfamiliar ending can sink an otherwise convincing name. Only allow
// this on word two after a high-confidence opening. Keep its weight below
// the strong-word threshold so a third word still has to confirm the run.
function phraseScore(word, afterOpening) {
    const value = score(word)
    if (afterOpening && word.length >= 4 && value <= 0 && value >= -3 &&
        score(word.slice(0, -1)) >= 2) return 2
    return value
}

// Keep whitespace offsets intact. Wait for a whole word before deciding
// whether a leading Hebrew token belongs to the English phrase.
function context(text, state) {
    state.total = state.strong = state.lettersSeen = state.ctx = state.value = state.len = 0
    const rules = Openings.rules
    const words = text.split(" ")
    let start = 0, offset = 0
    let afterOpening = false
    for (let i = 0; i < words.length-1; ++i) {
        const word = words[i]
        if (!word.length && offset === start) start++
        if (word.length) {
            const first = start === offset
            const key = map(word,false)
            const value = phraseScore(word, afterOpening)
            afterOpening = first && value >= 12
            if ((first || value <= 0) && Object.prototype.hasOwnProperty.call(rules.follow,key)) {
                let next = i+1
                while (next < words.length && !words[next]) next++
                if (next+1 >= words.length) return {start, waiting:true}
                if (!rules.follow[key].includes(map(words[next],false))) start = offset+word.length+1
            } else if (!rules.soft.includes(key) && ((first && rules.protect.includes(word)) || value <= 0)) {
                start = offset+word.length+1
            }
            if (value <= 0 || start > offset) state.strong = state.total = state.lettersSeen = 0
            else {
                state.total += value
                state.lettersSeen += word.length
                if (value >= 3 && word.length >= 2) state.strong++
            }
        }
        offset += word.length+1
    }
    return {start, waiting:false}
}

// Completed words are scored at their space boundary. During ordinary
// typing only one trigram of the current word changes.
function candidate(state,c) {
    const index = Model.il.indexOf(c)+1
    if (!index) state.value = -Infinity
    const slot = state.ctx*30+index
    state.value += parseInt(Model.weights.slice(slot*2,slot*2+2),16)-127
    state.ctx = slot % 900
    state.len++
    if (state.value <= 0) return 0
    const strong = state.strong + (state.len >= 2 && state.value >= 36 ? 1 : 0)
    const letters = state.lettersSeen + state.len
    const total = state.total + state.value/12
    if (strong >= 2 && letters >= 7 && total >= 20) return 2
    return letters >= 6 && total >= 12 ? 1 : 0
}

// All layouts share the same ordered physical keys. A word shared by two
// languages is ambiguous even when one is disabled. Never break ties by order.
const layouts = Object.keys(Languages.profiles)
function language(word, typing) {
    if (word.length < 2 || word.length > 16) return ""
    const key = word.slice(0,2), token = " " + word.slice(2) + " "
    let found = ""
    for (const id of layouts) {
        const profile = Languages.profiles[id]
        const range = profile.ranges[key]
        if (!range) continue
        const suffixes = profile.suffixes.slice(range[0],range[1])
        // After a short opener, a prefix in the active layout may become a real
        // word (e.g. "tbh thi" followed by "s"). Wait for its boundary.
        if (id === typing && suffixes.includes(token.slice(0,-1))) return ""
        if (!suffixes.includes(token)) continue
        if (found) return ""
        found = id
    }
    return found
}

function source(c) {
    if (c >= "a" && c <= "z") return "us"
    if (c >= "א" && c <= "ת") return "il"
    if ((c >= "а" && c <= "я") || c === "ё") return "ru"
    return ""
}

function accepts(id,c) {
    return c === " " || Languages.profiles[id].chars.includes(c)
}

function translate(text, from, to) {
    const a = Languages.profiles[from].chars, b = Languages.profiles[to].chars
    let result = ""
    for (const c of text) {
        const i = a.indexOf(c)
        result += i < 0 ? c : b[i]
    }
    return result
}

// Require two consecutive, unambiguous words in the same target profile.
// Offsets always refer to raw keystrokes, including repeated spaces.
function stream() {
    return {word:"",previous:"",letters:0,span:0,total:0,strong:0,lettersSeen:0,ctx:0,value:0,len:0}
}
function push(state,c,from) {
    if (c === " ") {
        let confirmed = ""
        if (state.word) {
            const id = language(state.word)
            if (!id || id === from || id !== state.previous)
                state.span = state.letters = 0
            if (id && id === state.previous && state.letters + state.word.length >= 6)
                confirmed = id
            state.previous = id !== from ? id : ""
            if (state.previous) {
                state.letters += state.word.length
                state.span += state.word.length
            }
            state.word = ""
        }
        if (state.span) state.span++
        return confirmed
    }
    const i = Languages.profiles[from].chars.indexOf(c)
    if (state.word.length <= 16) state.word += Languages.profiles.us.chars[i]
    if (!state.previous || state.letters + state.word.length < 6 || state.word.length < 2) return ""
    return language(state.word,state.letters <= 3 ? from : "") === state.previous ? state.previous : ""
}

// Keep identifiers, URL fragments, paths and command lines out of new routes.
function prose(prefix) {
    const line = prefix.slice(prefix.lastIndexOf("\n") + 1)
    return (!line || /[ \t]$/.test(line)) &&
           !/[\/@#=$<>_{}|\\:`]/.test(line) &&
           !/^\s*(sudo|git|npm|pnpm|yarn|cargo|python3?|pip|curl|echo|docker|cd|ls|make|ssh|bash|sh|const|let|var|def|return)\s/.test(line)
}
