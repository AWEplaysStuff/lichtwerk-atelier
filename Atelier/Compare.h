#pragma once
#include "Paint.h"
namespace atelier {
inline int parameter(int target) {
  switch(target){
    case Balance:return Warmth;
    case HaloPad:return Glow;
    case GrainPad:return Dust;
    case LowNode:return Shadows;
    case HighNode:return Highlights;
    default:return target>=Slide&&target<Slide+Dials?target-Slide:-1;
  }
}
inline S hint(int action) {
  static NSString *tips[]={
    @"Mischt die Farben. Effekte bleiben aktiv.",
    @"Regelt vor allem die Helligkeit der Mitten.",
    @"Spreizt helle und dunkle Bildbereiche.",
    @"Quer für Wärme, hoch für Magenta.",
    @"Links blasser, rechts kräftigere Farben.",
    @"Hält warme Hautfarben näher am Original.",
    @"Betont Licht und Schatten im Motiv.",
    @"Quer für die Farbe, hoch für mehr Glühen.",
    @"Quer für die Größe, hoch für mehr Korn.",
    @"Dunkelt die Bildränder ab.",
    @"Mischt die Lichtstimmung des Fotos ein.",
    @"Hochziehen hellt dunkle Flächen auf.",
    @"Herunterziehen dunkelt helle Flächen ab.",
    @"Tönt das Bild grün oder magenta.",
    @"Dämpft helle Spitzen in Schnee und Himmel.",
    @"Streut Licht um helle Kanten.",
    @"Färbt den Saum rot bis golden.",
    @"Verbreitert den farbigen Saum.",
    @"Rechts glühen nur die hellsten Kanten.",
    @"Vergrößert die einzelnen Körner.",
    @"Fügt dem Korn Farbunterschiede hinzu.",
    @"Links weicher, rechts schärfer.",
    @"Verbreitert den warmen Lichtschein.",
    @"Weißabgleich aus den Rohdaten, links kühler.",
    @"Gleicht einen Grün- oder Magentastich aus.",
    @"Belichtet aus den Rohdaten, mit Reserven in den Lichtern.",
    @"Holt Zeichnung aus fast weißen Flächen zurück.",
    @"Glättet Helligkeitsrauschen.",
    @"Entfernt farbige Flecken im Rauschen.",
    @"Schärft feine Strukturen aus den Rohdaten."
  };
  static_assert(std::size(tips)==Dials);
  int d=parameter(action);
  return d<0?nil:tips[d];
}
// Temporarily isolate this tool. Do not write to the undo stack or the saved grade.
inline void bypassTool(Edit &e,int action) {
  int k=parameter(action);
  if(k<0)return;
  switch(k){
    case Warmth:e.v[Warmth]=e.v[TintAxis]=0;break;
    case HaloRadius:case HaloCut:e.v[Glow]=0;break;
    case ScatterRadius:e.v[Scatter]=0;break;
    case GrainColor:e.v[GrainColor]=0;break;
    default:e.v[k]=0;break;
  }
}
}
