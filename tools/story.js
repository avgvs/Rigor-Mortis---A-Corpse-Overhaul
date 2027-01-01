// Makes src/StoryList.inc: node tools/story.js list.txt bodies.json switches.json
// list.txt: the people placed dead, in groups by stage, with the ID of the person in brackets. bodies.json: where each of them lies.
// switches.json: the nameless bodies that only appear with an event, and the switch the game flips for it
const fs = require('fs');
const [, , list, bodies, switches] = process.argv;
const groups = [[/^FRESH .*should be added/, 'kFresh'], [/^FRESH|^NEVER|^NOT IN/, null], [/^STIFF/, 'kStiff'], [/^SWOLLEN/, 'kSwollen'], [/^ROTTING/, 'kRotting'],
	[/^DRIED/, 'kDried'], [/^SKELETON/, 'kSkeleton'], [/^FROZEN/, 'kFrozen']];
const files = { '': 0, 'DLC1 ': 1, 'DLC2 ': 2 };
const B = JSON.parse(fs.readFileSync(bodies));
const S = JSON.parse(fs.readFileSync(switches));
const split = a_id => { const [f, h] = a_id.split(':'); return [+f, parseInt(h, 16)]; };
const hex = a_id => '0x' + a_id.toString(16).toUpperCase().padStart(6, '0');
let stage, people = 0;
const out = [];
for (const line of fs.readFileSync(list, 'latin1').split(/\r?\n/)) {
	const head = line.match(/^=== (.*) ===$/);
	if (head) {
		const g = groups.find(([a]) => a.test(head[1]));
		if (!g) throw Error('unknown group ' + line);
		stage = g[1];
		continue;
	}
	const id = line.match(/^- (.*?),.*\[(DLC\d )?([0-9A-F]{6})\]/);
	if (!id) { if (line.startsWith('- ')) throw Error('no ID: ' + line); continue; }
	if (!stage) continue;
	const base = files[id[2] || ''] + ':' + parseInt(id[3], 16).toString(16);
	const refs = B.filter(o => o.base === base);
	if (!refs.length) throw Error('nobody: ' + line);
	people++;
	for (const o of refs) { const [f, n] = split(o.id); out.push(`{ ${f}, ${hex(n)}, Stage::${stage} },  // ${id[1]}`); }
}
// Nameless ones that a quest turns on by itself: they have only just died when they appear
const own = new Set(S.tab.map(a => a[0]));
for (const o of B) {
	if (o.off && /TreasCorpse/i.test(o.e) && !own.has(o.id)) {
		const [f, n] = split(o.id);
		out.push(`{ ${f}, ${hex(n)}, Stage::kFresh },  // turned on by a quest, ${o.place}`);
	}
}
const nos = [...new Set(S.tab.map(a => a[1]))];
const text = ['// Made by tools/story.js', 'inline constexpr Listed kListed[]{', ...out.map(a => '\t' + a), '};', '',
	'// The switches, and whether the game begins with them on', 'inline constexpr Switch kSwitches[]{', ...nos.map(k => { const [f, n] = split(k); return `\t{ ${f}, ${hex(n)} },  // ${S.roots[k].e || 'no name'}`; }), '};', '',
	'// Which body comes with which. true = it is there while the switch is off', 'inline constexpr Tied kTied[]{', ...S.tab.map(([b, k, inv]) => { const [f, n] = split(b); return `\t{ ${f}, ${hex(n)}, ${nos.indexOf(k)}, ${!!inv} },`; }), '};', ''];
text[text.indexOf('// The switches, and whether the game begins with them on')] = '// The switches the game flips when something happens';
fs.writeFileSync(__dirname + '/../src/StoryList.inc', text.join('\r\n'));
console.log(people, 'people,', out.length, 'bodies,', nos.length, 'switches,', S.tab.length, 'tied');
