// La référence des scénarios de projets/HyperClap (chantier 9, étape H7 ; 2 décembre 2026) : les fonctions de Le Clap 1.0
// qui placent les plans (disposer, versV1, versV2, planV1Sous, lier), les commandes couper, supprimer, dupliquer,
// detacherSon, fonduEnchaine, fonduNoir, celles des marqueurs (marqueur, marqPrec, marqSuiv), ajouterAuMontage et
// retirerMedia sont lues dans le fichier de Le Clap, à
// l'exécution, et jouées sur les montages des scénarios. Rien de Le Clap n'est recopié ici : son code reste à son auteur
// (« tous droits réservés »), hors de ce dépôt.
//
//   node tests/montage-reference.js chemin/vers/le-clap.html
//
// tests/montage l'appelle si la variable GRYM_LE_CLAP désigne ce fichier. Le Clap compte en secondes ; les scénarios,
// en images à 30 images par seconde : chaque position est convertie à l'image la plus proche avant d'être comparée.
// Les gestes de la souris (glisser, réordonner, retailler) vivent dans les événements de la page, pas dans des
// fonctions : ici, la référence reçoit l'état que la règle GrymoiR a écrit (ordre, décalage, entrée, sortie) et
// vérifie que Le Clap le dispose aux mêmes images.
'use strict';
const fs = require('fs');
const vm = require('vm');

const chemin = process.argv[2];
if (!chemin) { console.error('Usage : node tests/montage-reference.js le-clap.html'); process.exit(2); }
const page = fs.readFileSync(chemin, 'utf8');

/* une déclaration « function nom( » et son corps, accolades équilibrées (le code lu n'a pas d'accolade dans ses textes) */
function fonction(nom) {
  let debut = page.indexOf('function ' + nom + '(');
  if (debut >= 6 && page.slice(debut - 6, debut) === 'async ') debut -= 6;   /* detacherSon */
  if (debut < 0) throw new Error('fonction « ' + nom + ' » introuvable dans ' + chemin);
  let i = page.indexOf('{', debut), n = 0;
  for (; i < page.length; i++) { if (page[i] === '{') n++; else if (page[i] === '}' && --n === 0) break; }
  return page.slice(debut, i + 1);
}
/* une commande du menu, « nom: () => { … }, » sur une ligne de l'objet CMD */
function commandeMenu(nom) {
  const m = page.match(new RegExp('^  ' + nom + ': (\\(\\) => .*\\}),$', 'm'));
  if (!m) throw new Error('commande « ' + nom + ' » introuvable dans ' + chemin);
  return 'this.' + nom + ' = ' + m[1] + ';';
}
/* une ligne « const nom = … ; » */
function ligne(nom) {
  const m = page.match(new RegExp('^const ' + nom + ' = .*$', 'm'));
  if (!m) throw new Error('« const ' + nom + ' » introuvable dans ' + chemin);
  return m[0];
}

const code = [ligne('media'), fonction('estVideo'), ligne('vit'), fonction('longueur'), fonction('disposer'),
  fonction('versV1'), fonction('versV2'), fonction('planV1Sous'), fonction('lier'), ligne('longP'), fonction('trouver'),
  fonction('plansSousTete'), fonction('couper'), fonction('supprimer'), fonction('dupliquer'), fonction('detacherSon'),
  fonction('fonduEnchaine'), fonction('fonduNoir'), commandeMenu('marqueur'), commandeMenu('marqPrec'), commandeMenu('marqSuiv'), ligne('extrait'),
  fonction('planV2'), fonction('ajouterAuMontage'), fonction('retirerMedia')].join('\n')
  + '\nthis.disposer = disposer; this.versV1 = versV1; this.versV2 = versV2; this.lier = lier;'
  + ' this.couper = couper; this.supprimer = supprimer; this.dupliquer = dupliquer; this.detacherSon = detacherSon;'
  + ' this.fonduEnchaine = fonduEnchaine; this.fonduNoir = fonduNoir; this.ajouterAuMontage = ajouterAuMontage;'
  + ' this.retirerMedia = retirerMedia;';

const FPS = 30, s = images => images / FPS, img = secondes => Math.round(secondes * FPS);
let compte = 0;
const ecarts = [];

/* un montage neuf, à la manière du banc des scénarios : sur V1, a.mkv de 0 à 90, b.png 60 images, c.mkv de 30 à 150,
   le carton « Fin » 90 images ; w.mkv (120 images) dans la médiathèque */
function banc() {
  const ctx = { P: null, SEL: null, TETE: 0, PREP: new Map(), toast() { }, memo() { }, changement() { }, arreter() { }, signal() { },
    attendre: () => Promise.resolve(), uid: () => 'n' + (++compte), tc: () => '', allerA(t) { ctx.TETE = t; },
    REG: { mode: 'simple' }, SELMED: null, confirmer: () => Promise.resolve(true), esc: x => x };
  vm.createContext(ctx);
  vm.runInContext(code, ctx);
  ctx.P = {
    fps: FPS, medias: [
      { id: 'ma', kind: 'video', dur: s(300) }, { id: 'mb', kind: 'image', dur: 0 }, { id: 'mc', kind: 'video', dur: s(300) },
      { id: 'mw', kind: 'video', dur: s(120), son: true }, { id: 'mm', kind: 'audio', dur: s(600), son: true }],
    v: [
      { id: 'a', type: 'media', mid: 'ma', in: 0, out: s(90), dur: 0, vol: 0.5 },
      { id: 'b', type: 'media', mid: 'mb', in: 0, out: 0, dur: s(60) },
      { id: 'c', type: 'media', mid: 'mc', in: s(30), out: s(150), dur: 0 },
      { id: 'e', type: 'carton', dur: s(90), fIn: 0, fOut: 0, nIn: 0, nOut: 0, carton: {} }],
    w: [], t: [], m: [], x: [], pistes: {}, marqueurs: []
  };
  ctx.P.medias[0].son = true;
  return ctx;
}
const plan = (ctx, id) => [...ctx.P.v, ...ctx.P.w, ...ctx.P.t, ...ctx.P.m, ...ctx.P.x].find(c => c.id === id);
function attendre(titre, ctx, attendus) {
  ctx.disposer();
  for (const [id, quoi, valeur] of attendus) {
    const c = plan(ctx, id);
    const vu = quoi === 'debut' ? img(c._d !== undefined && ctx.P.v.includes(c) ? c._d : c.debut)
      : quoi === 'ordre' ? ctx.P.v.indexOf(c) + 1
      : quoi === 'decal' ? img(c.decal || 0)
      : quoi === 'lien' ? (c.lien ? c.lien.id : 'absent')
      : quoi === 'ecart' ? img(c.lien.dec)
      : quoi === 'in' ? img(c.in) : quoi === 'out' ? img(c.out) : quoi === 'dur' ? img(c.dur)
      : quoi === 'muet' ? !!c.muet : quoi === 'vol' ? c.vol : undefined;
    if (vu !== valeur) ecarts.push(`${titre} : ${id}, ${quoi} : Le Clap donne ${vu}, le scénario attend ${valeur}`);
  }
}

let c;
c = banc(); attendre('le banc', c, [['a', 'debut', 0], ['b', 'debut', 90], ['c', 'debut', 150], ['e', 'debut', 270]]);
c = banc(); plan(c, 'a').out = s(60); attendre('raccourcir A', c, [['b', 'debut', 60], ['c', 'debut', 120], ['e', 'debut', 240]]);
c = banc(); plan(c, 'c').in = s(60); plan(c, 'a').in = s(87); attendre("rogner l'entrée", c, [['c', 'debut', 63], ['b', 'debut', 3]]);
c = banc(); plan(c, 'c').out = s(300); attendre('allonger C', c, [['e', 'debut', 420]]);
c = banc(); plan(c, 'b').dur = s(6); attendre('une image de 6 images', c, [['c', 'debut', 96]]);
c = banc(); plan(c, 'b').decal = s(10); attendre('un noir avant B', c, [['b', 'debut', 100], ['c', 'debut', 160]]);
c = banc(); plan(c, 'c').decal = s(-20); attendre('C sur la fin de B', c, [['c', 'debut', 130], ['e', 'debut', 250]]);
c = banc(); plan(c, 'c').decal = s(-57); attendre('C à 0,1 s de B', c, [['c', 'debut', 93], ['e', 'debut', 213]]);
c = banc(); plan(c, 'c').decal = s(-500); attendre('C retenu à 0,1 s de B', c, [['c', 'debut', 93]]);
c = banc(); plan(c, 'b').dur = s(200); plan(c, 'c').decal = s(-190); attendre('la fin la plus tardive', c, [['c', 'debut', 100], ['e', 'debut', 290]]);
c = banc(); { const v = c.P.v; c.P.v = [v[0], v[2], v[1], v[3]]; } attendre('C avant B', c, [['c', 'debut', 90], ['b', 'debut', 210], ['e', 'debut', 270]]);
c = banc(); { const v = c.P.v; c.P.v = [v[3], v[0], v[1], v[2]]; } attendre('le carton en tête', c, [['e', 'debut', 0], ['a', 'debut', 90], ['b', 'debut', 180], ['c', 'debut', 240]]);
c = banc(); plan(c, 'b').trans = s(100); attendre('transition 100', c, [['b', 'debut', 60], ['c', 'debut', 120]]);
c = banc(); plan(c, 'b').trans = s(20); attendre('transition 20', c, [['b', 'debut', 70], ['c', 'debut', 130]]);
c = banc(); plan(c, 'b').trans = s(30); plan(c, 'b').decal = s(10); attendre('transition et décalage positif', c, [['b', 'debut', 100]]);
c = banc(); plan(c, 'a').vitesse = 2; attendre('vitesse 2', c, [['b', 'debut', 45]]);
c = banc(); plan(c, 'a').vitesse = 2; plan(c, 'a').out = s(60); attendre('vitesse 2, sortie 60', c, [['b', 'debut', 30]]);
/* lier : le titre à l'image 100 suit B, à 10 images ; A raccourci, il est à 70 */
c = banc(); c.disposer(); { const t = { id: 't', debut: s(100), dur: s(90) }; c.P.t.push(t); c.lier('t', t, true); }
attendre('lier', c, [['t', 'lien', 'b'], ['t', 'ecart', 10]]);
plan(c, 'a').out = s(60); attendre('le titre suit B', c, [['t', 'debut', 70]]);
c = banc(); c.disposer(); { const t = { id: 't', debut: s(100), dur: s(90) }; c.P.t.push(t); c.lier('t', t, true); t.lien.dec = s(-200); delete t._ld; }
attendre('jamais avant zéro', c, [['t', 'debut', 0]]);
/* un son à 160 suit C ; C passe en tête */
c = banc(); c.disposer(); { const m = { id: 'm', mid: 'mm', debut: s(160), in: 0, out: s(300) }; c.P.m.push(m); c.lier('m', m, true); }
attendre('lier un son', c, [['m', 'lien', 'c'], ['m', 'ecart', 10]]);
{ const v = c.P.v; c.P.v = [v[2], v[0], v[1], v[3]]; } attendre('le son suit C', c, [['c', 'debut', 0], ['m', 'debut', 10]]);
/* B monte sur V2 à 100 : C garde sa place, le titre lié à B se délie */
c = banc(); c.disposer(); { const t = { id: 't', debut: s(100), dur: s(90) }; c.P.t.push(t); c.lier('t', t, true); }
c.versV2(plan(c, 'b'), s(100));
attendre('B sur V2', c, [['b', 'debut', 100], ['c', 'decal', 60], ['c', 'debut', 150], ['e', 'debut', 270], ['t', 'lien', 'absent'], ['t', 'debut', 100]]);
/* W descend de V2 sur V1 à 90 : il pousse la suite */
c = banc(); { const w = { id: 'w', type: 'media', mid: 'mw', debut: s(400), in: 0, out: s(60), dur: 0 }; c.P.w.push(w); c.versV1(w, s(90)); }
attendre('W sur V1', c, [['w', 'ordre', 2], ['w', 'debut', 90], ['w', 'decal', 0], ['b', 'debut', 150], ['c', 'debut', 210], ['e', 'debut', 330]]);
/* W comble le trou devant C (décalé de 100) : C ne bouge pas */
c = banc(); plan(c, 'c').decal = s(100); c.disposer();
{ const w = { id: 'w', type: 'media', mid: 'mw', debut: s(400), in: 0, out: s(60), dur: 0 }; c.P.w.push(w); c.versV1(w, s(150)); }
attendre('W dans le trou', c, [['w', 'debut', 150], ['c', 'decal', 40], ['c', 'debut', 250], ['e', 'debut', 370]]);

/* l'import (import.grym) : exemple-1.clap chargé tel quel dans Le Clap, puis disposé. Le titre c4 y est écrit à 151
   images, mais son lien (c2, à 2,033 s) le met à 136 : Le Clap le déplace à l'ouverture, l'import aussi. */
c = banc();
c.P = JSON.parse(fs.readFileSync(require('path').join(__dirname, 'clap', 'exemple-1.clap'), 'utf8')).projet;
c.P.fps = c.P.fps || FPS;
attendre("l'import de exemple-1.clap", c, [['c1', 'debut', 0], ['c2', 'debut', 75], ['c3', 'debut', 616], ['c4', 'debut', 136], ['c4', 'lien', 'c2'], ['s2', 'debut', 75], ['s1', 'debut', 0]]);
{ const c1 = c.P.v[0]; c1.dur = s(60); } attendre("l'import, le carton raccourci", c, [['c2', 'debut', 45], ['c4', 'debut', 106], ['s2', 'debut', 45]]);

/* les commandes (scénarios « couper… », « enlever… », « dupliquer… », « détacher le son… ») : la sélection et la tête de
   lecture de Le Clap tiennent lieu du plan et de l'instant que reçoit l'action GrymoiR */
function commande(ctx, nom, p, id, instant) { ctx.SEL = { p, id }; ctx.TETE = s(instant || 0); ctx.disposer(); ctx[nom](); return ctx.SEL && ctx.SEL.id; }
let n;
c = banc(); c.disposer();
{ const m = { id: 'm', mid: 'mm', debut: s(160), in: 0, out: s(300) }; c.P.m.push(m); c.lier('m', m, true); }
{ const t = { id: 't', debut: s(250), dur: s(90) }; c.P.t.push(t); c.disposer(); c.lier('t', t, true); }
plan(c, 'c').fOut = s(5); plan(c, 'c').fIn = s(4);
n = commande(c, 'couper', 'v', 'c', 200);
attendre('couper C à 200', c, [['c', 'out', 80], [n, 'in', 80], [n, 'out', 150], ['c', 'debut', 150], [n, 'debut', 200], [n, 'ordre', 4],
  ['e', 'ordre', 5], ['e', 'debut', 270], ['m', 'lien', 'c'], ['t', 'lien', n], ['t', 'ecart', 50], ['t', 'debut', 250]]);
if (img(plan(c, 'c').fOut) !== 0 || img(plan(c, n).fOut) !== 5 || img(plan(c, n).fIn) !== 0) ecarts.push('couper C à 200 : les fondus');
c = banc(); n = commande(c, 'couper', 'v', 'b', 100);
attendre('couper B à 100', c, [['b', 'dur', 10], [n, 'dur', 50], [n, 'debut', 100], ['c', 'debut', 150]]);
c = banc(); c.P.t.push({ id: 't', debut: s(100), dur: s(90) }); n = commande(c, 'couper', 't', 't', 130);
attendre('couper le titre à 130', c, [['t', 'dur', 30], [n, 'debut', 130], [n, 'dur', 60]]);
c = banc(); c.P.m.push({ id: 'm', mid: 'mm', debut: s(20), in: s(100), out: s(200) }); n = commande(c, 'couper', 'm', 'm', 50);
attendre('couper le son à 50', c, [['m', 'out', 130], [n, 'in', 130], [n, 'out', 200], [n, 'debut', 50]]);
c = banc(); c.P.w.push({ id: 'w', type: 'media', mid: 'mw', debut: 0, in: 0, out: s(120), dur: 0 }); n = commande(c, 'couper', 'w', 'w', 40);
attendre('couper W à 40', c, [['w', 'out', 40], [n, 'in', 40], [n, 'debut', 40]]);
c = banc(); c.disposer(); { const t = { id: 't', debut: s(100), dur: s(90) }; c.P.t.push(t); c.lier('t', t, true); }
commande(c, 'supprimer', 'v', 'b');
attendre('enlever B', c, [['c', 'debut', 90], ['e', 'debut', 210], ['t', 'lien', 'absent'], ['t', 'debut', 100]]);
c = banc(); plan(c, 'b').decal = s(10); n = commande(c, 'dupliquer', 'v', 'b');
attendre('dupliquer B', c, [[n, 'ordre', 3], [n, 'decal', 0], ['b', 'debut', 100], [n, 'debut', 160], ['c', 'debut', 220], ['e', 'debut', 340]]);
c = banc(); c.P.t.push({ id: 't', debut: s(30), dur: s(90) }); n = commande(c, 'dupliquer', 't', 't');
attendre('dupliquer le titre', c, [[n, 'debut', 120]]);
c.disposer(); c.lier('t', plan(c, 't'), true); n = commande(c, 'dupliquer', 't', 't');
attendre('dupliquer le titre lié', c, [[n, 'lien', 'a'], [n, 'ecart', 120], [n, 'debut', 120]]);
c = banc(); c.P.m.push({ id: 'm', mid: 'mm', debut: s(20), in: s(100), out: s(200) }); n = commande(c, 'dupliquer', 'm', 'm');
attendre('dupliquer le son', c, [[n, 'debut', 120], [n, 'in', 100]]);

/* le fondu enchaîné posé puis ôté sur B ; le fondu au noir, le son d'entrée de A déjà à 60 images */
c = banc(); commande(c, 'fonduEnchaine', 'v', 'b');
attendre('fondu enchaîné', c, [['b', 'debut', 60], ['c', 'debut', 120]]);
if (img(plan(c, 'b').trans) !== 30) ecarts.push('fondu enchaîné : la transition');
commande(c, 'fonduEnchaine', 'v', 'b'); attendre('fondu enchaîné ôté', c, [['b', 'debut', 90]]);
c = banc(); plan(c, 'a').fIn = s(60); c.fonduNoir();
{ const vu = [img(plan(c, 'a').nIn), img(plan(c, 'e').nOut), img(plan(c, 'a').fIn), img(plan(c, 'e').fOut)].join(); if (vu !== '30,45,60,45') ecarts.push('fondu au noir posé : ' + vu); }
c.fonduNoir();
{ const vu = [img(plan(c, 'a').nIn), img(plan(c, 'e').nOut), img(plan(c, 'a').fIn), img(plan(c, 'e').fOut)].join(); if (vu !== '0,0,60,45') ecarts.push('fondu au noir ôté : ' + vu); }
/* les repères : posés à 120 puis 40, numérotés dans l'ordre de pose ; le suivant de 0, le précédent de 100 */
c = banc(); c.TETE = s(120); c.marqueur(); c.TETE = s(40); c.marqueur();
{ const noms = c.P.marqueurs.map(m => m.nom + '@' + img(m.t)).join(); if (noms !== 'Repère 2@40,Repère 1@120') ecarts.push('repères : Le Clap donne ' + noms); }
c.P.marqueurs = c.P.marqueurs.filter(m => m.nom !== 'Repère 1');
c.TETE = s(100); c.marqPrec(); if (img(c.TETE) !== 40) ecarts.push('repère précédent : ' + img(c.TETE));
c.TETE = 0; c.marqSuiv(); if (img(c.TETE) !== 40) ecarts.push('repère suivant : ' + img(c.TETE));
c.TETE = s(40); c.marqSuiv(); if (img(c.TETE) !== 40) ecarts.push('pas de repère après 40 : ' + img(c.TETE));

/* la médiathèque : un son ajouté au montage (extraits 0 à 300, puis 100 à 200), une image ajoutée */
c = banc();
{ const mm = c.P.medias.find(m => m.id === 'mm'); mm.selIn = 0; mm.selOut = s(300); c.ajouterAuMontage(mm);
  mm.selIn = s(100); mm.selOut = s(200); c.ajouterAuMontage(mm);
  const [m1, m2] = c.P.m, vu = [img(m1.debut), m1.vol, img(m1.fIn), img(m1.fOut), img(m2.debut), img(m2.in)].join();
  if (vu !== '0,0.6,30,60,300,100') ecarts.push('un son ajouté au montage : Le Clap donne ' + vu);
  c.ajouterAuMontage(c.P.medias.find(m => m.id === 'mb'));
  if (c.P.v[c.P.v.length - 1].zoom !== true) ecarts.push('une image ajoutée au montage : pas de zoom'); }

(async () => {
  /* retirer C.mkv, posé aussi sur V2, un titre lié au plan C */
  c = banc(); c.P.w.push({ id: 'w', type: 'media', mid: 'mc', debut: s(400), in: 0, out: s(60), dur: 0 }); c.disposer();
  { const t = { id: 't', debut: s(200), dur: s(90) }; c.P.t.push(t); c.lier('t', t, true); }
  await c.retirerMedia('mc'); c.disposer();
  attendre('retirer un média', c, [['e', 'debut', 150], ['t', 'lien', 'absent'], ['t', 'debut', 200]]);
  if (c.P.v.length !== 3 || c.P.w.length !== 0 || c.P.medias.some(m => m.id === 'mc')) ecarts.push('retirer un média : ce qui reste');

  c = banc(); c.SEL = { p: 'v', id: 'a' }; c.disposer(); await c.detacherSon(); n = c.SEL.id;
  attendre('détacher le son de A', c, [[n, 'debut', 0], [n, 'in', 0], [n, 'out', 90], [n, 'vol', 0.5], [n, 'lien', 'a'], [n, 'ecart', 0], ['a', 'muet', true]]);
  c.SEL = { p: 'v', id: 'a' }; await c.detacherSon();
  if (c.P.x.length !== 1) ecarts.push('détacher deux fois : Le Clap donne ' + c.P.x.length + ' sons, le scénario en attend 1');
  c.P.w.push({ id: 'w', type: 'media', mid: 'mw', debut: s(30), in: 0, out: s(120), dur: 0 }); c.SEL = { p: 'w', id: 'w' }; await c.detacherSon(); n = c.SEL.id;
  attendre('détacher le son de W', c, [[n, 'debut', 30], [n, 'lien', 'absent']]);

  if (ecarts.length) { for (const e of ecarts) console.log('ÉCART : ' + e); process.exit(1); }
  console.log("Le Clap est d'accord : toutes les positions des scénarios sont celles que donne son code.");
})();
