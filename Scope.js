// Shared parser for the scope picker. Persist only an explicit mode, exact
// app identifiers, layout IDs and the sound preference. Unknown modes default to panel.
// No application titles, executable arguments or input text.
function ids(values) {
    if (!Array.isArray(values)) return []
    return values.filter((s,i) => typeof s === "string" &&
        /^[a-zA-Z0-9._-]{1,128}$/.test(s) && values.indexOf(s) === i)
}
function load(data) {
    let p
    try { p = JSON.parse(data) } catch (e) {}
    if (!p || !["system","apps","panel"].includes(p.scope))
        return {scope:"panel",apps:[],sound:true,languages:languages()}
    return {scope:p.scope, apps:ids(p.apps).slice(0,64), sound:p.sound !== false, languages:languages(p.languages)}
}
function toggle(values,app) {
    return values.includes(app) ? values.filter(s => s !== app) : ids(values.concat([app])).slice(0,64)
}

function languages(values) {
    const supported = ["us","il","ru"]
    if (values === undefined) return supported
    if (!Array.isArray(values) || values.length > supported.length) return []
    return supported.filter(id => values.includes(id))
}
