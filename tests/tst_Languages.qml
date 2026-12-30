// Synthetic input only. Use independent keyboard examples as well as round trips.
import QtQuick
import QtTest
import ".."
import "../Pilot.js" as Pilot
import "../Scope.js" as Scope

TestCase {
    name: "Languages"
    when: windowShown
    width: 620; height: 320
    visible: true
    PilotEdit { id: edit; anchors.fill: parent }
    SignalSpy { id: requests; target: edit; signalName: "layoutRequested" }
    SignalSpy { id: alerts; target: edit; signalName: "alert" }
    function init() {
        edit.discard()
        edit.mode = "auto"
        edit.languages = ["us","il","ru"]
        edit.activeLayout = "auto"
        edit.forceActiveFocus()
        requests.clear()
        alerts.clear()
    }
    function type(s) {
        for (const c of s) if (!edit.handle(c)) edit.insert(edit.cursorPosition,c)
    }
    function test_routes_data() {
        return [
            ["us","il","akuo guko","שלום עולם"],
            ["us","il","tbh tuvc t, vneks, akh","אני אוהב את המקלדת שלי"],
            ["us","il","akuo nv akunl","שלום מה שלומך"],
            ["us","il","cuer yuc","בוקר טוב"],
            ["us","il",",usv rcv","תודה רבה"],
            ["us","il","tbh rumv kkf, vch,v","אני רוצה ללכת הביתה"],
            ["us","il","nv eurv","מה קורה"],
            ["il","us","יקךךם 'םרךג","hello world"],
            ["us","ru","ghbdtn vbh","привет мир"],
            ["us","ru","rfr ltkf","как дела"],
            ["ru","us","руддщ цщкдв","hello world"],
            ["ru","us","пщщв  ьщктштп","good  morning"],
            ["il","ru","עינגאמ הני","привет мир"],
            ["ru","il","флгщ пглщ","שלום עולם"],
        ].map(v=>({tag:v[0]+"/"+v[1]+"/"+v[2],from:v[0],to:v[1],keys:v[2],expected:v[3]}))
    }
    function test_routes(data) {
        edit.activeLayout = data.from
        type(data.keys)
        compare(edit.text,data.expected)
        compare(requests.signalArguments.map(a=>a[0]),[data.to])
        compare(alerts.count,1)
        edit.activeLayout = data.to
        keyClick(Qt.Key_Z, Qt.ControlModifier)
        compare(edit.text,data.keys)
        compare(requests.signalArguments.map(a=>a[0]),[data.to,data.from])
    }
    function test_pairOnly_data() { return test_routes_data() }
    function test_pairOnly(data) {
        edit.languages = [data.to, data.from]
        test_routes(data)
    }
    function test_disabledDestination_data() { return test_routes_data() }
    function test_disabledDestination(data) {
        edit.languages = ["us","il","ru"].filter(id => id !== data.to)
        edit.activeLayout = data.from
        type(data.keys)
        compare(edit.text,data.keys)
        compare(requests.count,0)
    }
    function test_ambiguousEvidence() {
        // Same keys map to words in more than one vocabulary.
        for (const word of ["go","here","aku"]) compare(Pilot.language(word),"")
        for (const pair of ["akuo ghbdtn","ghbdtn guko","here guko","akuo here"]) {
            edit.discard()
            type(pair)
            compare(edit.text,pair)
            compare(requests.count,0)
        }
    }
    function test_preserve_data() {
        const rows = {
          us:["a","tbh","tbh this looks good","akuo","akuo x","ghbdtn","hello world","how are you doing today",
              "bonjour tout le monde","buenos dias amigos","como estas hoy","guten morgen welt",
              "ciao a tutti","ola bom dia","good morning everyone","git push origin main",
              "npm run dev","sudo echo akuo guko","https://akuo guko","/tmp/akuo guko",
              "user@akuo guko","const x = akuo guko","snake_case akuo guko",
              "if (x > 42) return true","wxyz ufjdq","12345","hello שלום мир"],
          il:["שלום מה שלומך היום","בוקר טוב לכולם","אני רוצה לכתוב בעברית","תודה רבה","גם","היי מה קורה"],
          ru:["привет мир","как у тебя дела","добрый день","спасибо большое","я хочу писать по русски"],
          fr:["akuo guko","bonjour les amis"], de:["ghbdtn vbh"], ua:["руддщ цщкдв"],
          ara:["مرحبا بالعالم"], gr:["καλημέρα κόσμε"], jp:["こんにちは 世界"], cn:["你好 世界"]
        }
        let result = []
        for (const id of Object.keys(rows))
            for (const s of rows[id]) result.push({tag:id+"/"+s,layout:id,s:s})
        return result
    }
    function test_preserve(data) {
        edit.activeLayout = data.layout
        type(data.s)
        compare(edit.text,data.s)
        compare(requests.count,0)
        verify(!edit.canRevert)
    }
    function test_scope() {
        compare(Scope.load('{"scope":"system"}').languages,["us","il","ru"])
        compare(Scope.load('{"scope":"system","languages":["xx","il","il"]}').languages,["il"])
        compare(Scope.load('{"scope":"system","languages":null}').languages,[])
        for (const ids of [[],["us"],["ru","us"],["ru","il"]]) {
            edit.discard()
            edit.languages = ids
            edit.activeLayout = "us"
            type("akuo guko")
            compare(edit.text,"akuo guko")
            compare(requests.count,0)
        }
    }
    function test_mixedPrefix() {
        type("hello world  akuo  guko")
        compare(edit.text,"hello world  שלום  עולם")
        verify(edit.revert())
        compare(edit.text,"hello world  akuo  guko")
    }
    function test_manualLayout() {
        edit.activeLayout = "us"
        type("akuo guko")
        edit.activeLayout = "il"
        type(" חברים")
        edit.activeLayout = "ru"
        type(" привет")
        compare(edit.text,"שלום עולם חברים привет")
        compare(requests.count,1)
    }
    function test_switchWhileTyping() {
        edit.activeLayout = "us"
        type("akuo ")
        edit.activeLayout = "ru"
        edit.activeLayout = "us"
        type("guko")
        compare(edit.text,"akuo guko")
        compare(requests.count,0)
    }
    function test_assistAndAlert() {
        edit.mode = "alert"
        type("akuo guko")
        compare(alerts.count,1)
        verify(!edit.correct())
        compare(requests.count,0)
        edit.discard()
        edit.mode = "assist"
        type("ghbdtn vbh")
        compare(edit.text,"ghbdtn vbh")
        verify(edit.correct())
        compare(edit.text,"привет мир")
        compare(requests.signalArguments.map(a=>a[0]),["ru"])
    }
    function test_pasteAndEdit() {
        edit.insert(0,"akuo ")
        type("guko")
        compare(edit.text,"akuo guko")
        edit.discard()
        edit.mode = "assist"
        type("akuo guko")
        edit.select(0,4)
        verify(!edit.correct())
        compare(requests.count,0)
    }
    function test_roundTrip() {
        const keys = "`qwertyuiop[]asdfghjkl;'zxcvbnm,./"
        for (const from of ["us","il","ru"])
            for (const to of ["us","il","ru"]) {
                const raw = Pilot.translate(keys,"us",from)
                compare(Pilot.translate(Pilot.translate(raw,from,to),to,from),raw)
            }
    }
}
