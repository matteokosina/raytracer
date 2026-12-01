#pagebreak()
#let bmod = math.class("binary", [mod])
=  Aufgabe 2: Raumunterteilung mittels k-d-Baum und AABB-Slab-Test

== Motivation und mathematische Grundlagen der Raumunterteilung
Bei komplexen 3D-Szenen mit Tausenden bis Millionen von Dreiecken skaliert der naive Brute-Force-Ansatz streng linear $O(N)$ bezüglich der Anzahl $N$ der geometrischen Primitiven. Da für jeden Primär-, Schatten- und Sekundärstrahl ausnahmslos jedes Dreieck auf einen Schnittpunkt geprüft werden muss, sinkt die Bildsynthese-Performanz bei hochaufgelösten Szenen drastisch. 

Zur Reduktion der durchschnittlichen Zahl an Schnittpunkttests wird eine hierarchische, medianbasierte Baumstruktur in Form eines dreidimensionalen k-d-Baums ($k$-dimensionaler Baum) eingesetzt. Die Implementierung gruppiert Dreiecke anhand ihrer Schwerpunkte und versieht jeden Knoten mit einer achsenparallelen Bounding-Box (Axis-Aligned Bounding Box, AABB). Sehstrahlen müssen dadurch nur gegen Dreiecke in Teilbäumen getestet werden, deren AABB der Strahl tatsächlich schneidet. Eine logarithmische Laufzeit ist nicht für jeden Strahl garantiert, da sich die AABBs der Kindknoten überlappen können.

== Achsenparallele Begrenzungsboxen (AABB) und der Slab-Test
Jedes Dreieck sowie jeder Knoten im k-d-Baum wird durch eine Minimal- und Maximal-Koordinate im 3D-Raum umrahmt:
$ "AABB" = [x_min, x_max] times [y_min, y_max] times [z_min, z_max] $

Die schnelle Schnittpunktprüfung zwischen einem Strahl $R(t) = O + t \cdot D$ und einer AABB erfolgt über den sogenannten *Slab-Test*. Eine AABB lässt sich als Schnittmenge von drei achsenparallelen Intervallen ("Slabs") auffassen. Für jede Raumachse $i \in \{x, y, z\}$ werden die Eintritts- und Austrittsparameter $t_{text("near"), i}$ und $t_{text("far"), i}$ berechnet:
$ t_{text("near"), i} = frac(x_{text("min"), i} - O_i,D_i), quad \ t_{text("far"), i} = frac(x_{text(max), i} - O_i,D_i) $

Falls die Richtungskomponente $D_i$ negativ ist, kehren sich Eintritts- und Austrittspunkt um ($t_{text(min), i} = \min(t_{text("near"), i}, t_{text("far"), i})$). Das zugelassene Schnittintervall $[t_\min, t_max]$ für die gesamte AABB ergibt sich über alle drei Achsen durch das globale Maximum der Eintrittszeiten und das globale Minimum der Austrittszeiten:
$ t_{text("entry")} = max(t_{text(min), x), t_{text(min), y}, t_{text(min), z}), quad t_{text("exit")} = min(t_{text(max), x}, t_{text(max), y}, t_{text(max), z}) $

Ein Schnittpunkt mit der AABB existiert genau dann, wenn $t_{text("entry")} lt.eq t_{text("exit")}$ gilt und das Intervall $[t_{text("entry")}, t_{text("exit")}]$ mit dem gültigen Strahlintervall $[t_\min, t_max]$ überlappt. Ist der Richtungsanteil exakt null ($D_i = 0$), prüft der Algorithmus direkt, ob der Strahlursprung $O_i$ außerhalb des Intervalls $[x_{text(min), i}, x_{text(max), i}]$ liegt, und bricht in diesem Fall mit `false` ab, um Divisionen durch Null zu vermeiden. Kleine, aber nicht nullende Richtungsanteile werden weiterhin regulär behandelt.

== Software-Architektur und Einbindung
Die Integration der Beschleunigungsstruktur in das Gesamtsystem erfolgt ohne Performance-Verluste in der innersten Render-Schleife. Wie im Klassendiagramm im Anhang (@fig:class-diagram-full-2) dargestellt, verwaltet die zentrale Klasse `World` die Szene. Bei Übergabe des Kommandozeilen-Flags `--kdtree` wird nach dem Laden der Geometrie einmalig der `KDTree` konstruiert.

Jeder Knoten im Baum wird durch die Struktur `KDNode` repräsentiert:
- *Innere Knoten:* Speichern die Schnittachse ($X=0, Y=1, Z=2$), den Schnittwert (Split-Position), die umfassende `AABB` sowie Smart-Pointer (`std::unique_ptr<KDNode>`) auf das linke und rechte Kind.
- *Blattknoten:* Enthalten die `AABB` sowie eine Liste von Indizes (`std::vector<std::size_t>`). Diese Indizes verweisen auf die zentral im `KDTree` gespeicherten Dreiecke.

Die Abfrage `KDTree::hit(...)` kapselt die Traversierung vollständig. Dadurch bleibt die Schnittstelle des Renderers unverändert, und die Wahl zwischen Brute-Force und k-d-Baum erfolgt ohne per-Ray Branching vor dem Start der Bildsynthese.

== k-d-Baum-Konstruktion mittels Median-Split
Der Aufbau des k-d-Baums erfolgt rekursiv nach der Top-Down-Strategie mit einem **Median-Split** der Dreiecksmittelpunkte (Centroids):

1. **Begrenzungsbox berechnen:** Für die Menge der im aktuellen Knoten enthaltenen Dreiecke wird die minimale und maximale Begrenzungsbox (`AABB`) ermittelt.
2. **Abbruchbedingungen prüfen:** Ein Knoten wird als Blattknoten finalisiert, wenn die Anzahl der Dreiecke höchstens sechs beträgt oder die maximale Rekursionstiefe $d_max = 20$ erreicht ist.
3. **Achsenwahl & Partitionierung:** Die Schnittachse wechselt zyklisch auf jeder Baumebene ($d bmod 3$, also $X arrow.r Y arrow.r Z arrow.r X$). Die Dreiecke werden anhand ihrer Schwerpunktkoordinaten entlang der gewählten Achse partitioniert. Der Split-Wert wird an die Schwerpunktkoordinate des Median-Dreiecks gelegt; `std::nth_element` bestimmt hierfür das Median-Element, ohne die gesamte Liste vollständig zu sortieren.
4. **Kindknoten erzeugen:** Die untere Hälfte der Schwerpunkt-Indizes wird dem linken, die obere Hälfte dem rechten Kindknoten zugewiesen. Jedes Dreieck wird genau einem Kind zugeordnet; es wird nicht anhand seiner AABB dupliziert. Die AABBs der Kindknoten können sich deshalb geometrisch überlappen.

Der Median-Split garantiert einen im Wesentlichen balancierten Baum mit ausgeglichener Dreiecksverteilung, was die durchschnittliche Traversierungstiefe minimiert.

== Traversierung und Early-Exit-Optimierung
Beim Rendern durchläuft ein Strahl den k-d-Baum rekursiv:
1. **AABB-Vorabprüfung:** Triff der Strahl die `AABB` des aktuellen Knotens nicht (Slab-Test liefert `false`), wird der gesamte Teilbaum sofort verworfen.
2. **Blattknoten:** Bei Erreichen eines Blattes wird der Strahl gegen alle enthaltenen Dreiecke auf Schnittpunkte geprüft (unter Verwendung von Badouel oder Möller-Trumbore).
3. **Innere Knoten:** Der Teilbaum auf der Seite des Strahlursprungs wird anhand der Split-Achse zuerst traversiert. Wird dort ein Treffer gefunden, verkleinert der Code den aktuellen oberen Strahlparameter `closest`. Anschließend wird auch das zweite Kind aufgerufen, aber dessen AABB-Test verwendet bereits dieses verkleinerte Intervall. Liegt die zweite Box vollständig dahinter oder wird sie nicht getroffen, wird der Teilbaum dort verworfen.

== Empirische Evaluation und Messergebnisse
Um den Einfluss der Beschleunigungsstruktur in Kombination mit den beiden Schnittpunkt-Algorithmen aus Aufgabe 1 zu bewerten, wurde die Testszene mit $N = 18.032$ Dreiecken bei $640 times 360$ Pixeln vermessen. Verwendet wurden ein Release-Build, ein Warm-up-Lauf und drei gewertete Läufe pro Variante. Die Laufzeit umfasst das Laden der Szene, das Rendering und das Schreiben der BMP-Datei.

Die nachfolgende Tabelle stellt die Renderlaufzeiten sowie die erzielten Beschleunigungsfaktoren (Speedups) gegenüber:

#table(
  columns: (2.2fr, 1.5fr, 1.5fr, 1.3fr),
  align: (left, right, right, right),
  [*Schnittpunkt-Algorithmus*], [*Brute-Force Mittelwert ± σ [ms]*], [*k-d-Baum Mittelwert ± σ [ms]*], [*Speedup [-]*],
  [Badouel], [123899 ± 1506], [1129 ± 13], [*109.74x*],
  [Möller–Trumbore], [38181 ± 70], [1072 ± 38], [*35.63x*]
)

*Diskussion der Ergebnisse:*
Der k-d-Baum reduziert die Zahl der Dreieckstests gegenüber Brute Force von $9.647.480.640$ auf durchschnittlich $11.394.962$ bei Badouel beziehungsweise $11.383.645$ bei Möller-Trumbore. Dafür wurden durchschnittlich etwa $29.117.490$ beziehungsweise $29.107.284$ AABB-Tests durchgeführt. Die zusätzlichen Box-Tests sind deutlich günstiger als die eingesparten Dreieckstests.

Bei Badouel sinkt die mittlere Laufzeit von $123.899$ s auf $1.129$ s, was einem Speedup von $109.74$ entspricht. Bei Möller-Trumbore sinkt sie von $38.181$ s auf $1.072$ s, entsprechend einem Speedup von $35.63$. Der geringere Speedup bei Möller-Trumbore entsteht dadurch, dass der einzelne Dreieckstest bereits deutlich günstiger ist und die AABB-Traversierung dadurch einen größeren Anteil der verbleibenden Laufzeit ausmacht.
