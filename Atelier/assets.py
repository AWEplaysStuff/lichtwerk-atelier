from pathlib import Path
import array,json,sys,shutil
out=Path(sys.argv[1])
looks=Path('App/Looks')
order=['mood_teal_orange','mood_goldene_stunde','mood_stiller_winter','mood_low_key',
       'mood_nordic_noir','mood_70er_film','mood_bleach_bypass','mood_pastell_traum']
items=json.loads((looks/'looks.json').read_text())
items.sort(key=lambda i: order.index(i['file']) if i['file'] in order else 8)
assert len(items)==18
film=['Sanfte Hauttöne, warmes Licht','Sonnig und nostalgisch','Klare Farben und tiefes Blau','Leuchtendes Rot und Gelb','Dichte Schatten, kräftiger Kontrast','Helles Grün und weiche Pastelltöne','Frisches Grün in den Schatten','Kinokopie für Kunstlicht','Kino bei Tageslicht','Feines Korn, klare Lichter']
moods=['Warme Haut vor kühlem Hintergrund','Weiches, warmes Abendlicht','Stille Winterfarben in Blaugrau','Warme Lichtinseln und tiefes Schwarz','Kühle Schatten und wenig Farbe','Cremige Lichter und olivgrüne Natur','Raues Silber und kräftiger Kontrast','Rosa Licht und mintgrüne Schatten']
with (out/'colors.bin').open('wb') as f:
 for j,item in enumerate(items):
  item['amount']=50
  item['desc']=film[j-8] if j>=8 else moods[j]
  a=array.array('f',(float(x) for l in (looks/(item['file']+'.cube')).read_text().splitlines() if l and l[0] in '0123456789-.' for x in l.split()))
  assert len(a)==33**3*3
  a.tofile(f)
(out/'looks.json').write_text(json.dumps(items,ensure_ascii=False,indent=2))
shutil.copy(next(Path('Showcase/Film-LUTs').glob('*/SPEKTRAFILM_LICENSE.txt')),out)
(out/'CHANGELOG.txt').write_text('''Film LUTs © 2026 Andrea Volpato, spektrafilm 0.3.4, CC BY-SA 4.0
https://github.com/andreavolpato/spektrafilm
https://creativecommons.org/licenses/by-sa/4.0/
The ten film LUTs in colors.bin are adaptations under the same license.
App/bake_looks.py applied 0.6 linear exposure before trilinear resampling
on a 33³ Rec.709 lattice. Atelier/assets.py packed float RGB samples in
looks.json order. See SPEKTRAFILM_LICENSE.txt for the original notice.
''')
