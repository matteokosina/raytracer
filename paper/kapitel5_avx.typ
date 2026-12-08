#pagebreak()
= Aufgabe 3: AVX2-Ray-Packet-Tracing

== SIMD-Vektorisierung und Hardware-Parallelisierung

Bei der normalen Berechnung wird ein Strahl nach dem anderen verarbeitet. Der
Prozessor muss dann dieselbe Rechenanweisung immer wieder für einzelne Werte
ausführen. AVX2 bietet eine Möglichkeit, mehrere gleiche Rechnungen zu
bündeln. Ein AVX2-Register ist 256 Bit groß. Da unser Raytracer `double`-Werte
verwendet und ein `double` 64 Bit benötigt, passen vier Werte gleichzeitig in
ein Register.

Das bedeutet konkret: Statt nur einen Strahl zu testen, kann der Raytracer zum
Beispiel die X-Koordinaten von vier Strahlen in einer Operation berechnen. Das
ist keine zusätzliche inhaltliche Näherung. Die vier Strahlen werden weiterhin
getrennt ausgewertet, aber die Hardware führt die gleiche Rechenart parallel
für alle vier Werte aus.

Dafür werden die Daten passend im Speicher abgelegt. Bei einem Array of
Structures (AoS) würden Ursprung und Richtung jedes Strahls direkt
hintereinander stehen. Für SIMD ist ein Structure of Arrays (SoA) besser:
`ox`, `oy` und `oz` enthalten die vier X-, Y- und Z-Koordinaten der Ursprünge.
`dx`, `dy` und `dz` enthalten entsprechend die Richtungen. So kann eine
Instruktion vier Werte direkt laden. `alignas(32)` sorgt dafür, dass die Daten
an einer 32-Byte-Grenze beginnen, also zur Größe eines AVX2-Registers passen.
Die inversen Richtungen werden beim Erzeugen des Packets einmal berechnet und
später beim Slab-Test wiederverwendet.

== Kohärente Ray-Packet-Tracing (2 x 2 Bündelung)

Die Kamera nimmt immer vier benachbarte Pixel zusammen: `(x,y)`, `(x+1,y)`,
`(x,y+1)` und `(x+1,y+1)`. Für diese Pixel werden vier Primärstrahlen erzeugt
und in einem `RayPacket4` gespeichert. Benachbarte Pixel sehen meistens in eine
ähnliche Richtung. Diese Eigenschaft nennt man Kohärenz und sie ist wichtig,
damit die Packet-Berechnung sinnvoll genutzt werden kann.

Anschließend prüft der AVX2-Möller-Trumbore-Test alle vier Strahlen gegen das
gleiche Dreieck. Er berechnet gleichzeitig die notwendigen Kreuzprodukte, die
baryzentrischen Koordinaten `u` und `v` sowie die Entfernung `t`. Für jeden
Strahl wird danach entschieden, ob ein Treffer vorliegt. Diese vier einzelnen
Entscheidungen werden als vierstellige Maske gespeichert: Ein gesetztes Bit
bedeutet Treffer, ein nicht gesetztes Bit bedeutet kein Treffer.

Beim AABB-Test funktioniert das ähnlich. Für jede der drei Achsen wird
geprüft, wann ein Strahl in die Bounding Box eintritt und wann er sie wieder
verlässt. Wenn sich die Intervalle einer Lane nicht überschneiden, kann dieser
Strahl die Box nicht treffen und wird verworfen.

Der Renderer entscheidet vor dem Start der großen Schleife, ob er den
skalaren oder den Packet-Modus verwendet. Dadurch muss nicht für jedes Pixel
erneut ein CLI-Flag geprüft werden. Sekundär- und Schattenstrahlen werden
weiterhin einzeln berechnet. Sie entstehen an unterschiedlichen Stellen in
der Szene und sind deshalb normalerweise nicht so gut gebündelt wie die
Primärstrahlen.

== Empirische Evaluation

Die folgende Tabelle zeigt drei gewertete Läufe nach einem Warm-up mit der
identischen Szene (`teapot_n_glass.obj`) bei 640 x 360 Pixeln. Die Laufzeit
umfasst Laden, Rendering und BMP-Ausgabe. Angegeben sind Mittelwert und
Standardabweichung in Millisekunden.

#table(
  columns: (2.8fr, 1.4fr, 1.4fr, 1.2fr),
  align: (left, right, right, right),
  [*Variante*], [*Zeit [ms]*], [*σ [ms]*], [*Speedup [-]*],
  [Skalarer Möller-Trumbore-Renderer], [43064], [799], [1.000x],
  [2 x 2 Ray-Packet-Renderer], [44104], [428], [0.976x],
)

Die Messung wurde auf einem MacBook Pro mit Apple-M1-Prozessor (arm64)
durchgeführt. Auf dieser ARM64-Architektur stehen keine x86-AVX2-
Instruktionen zur Verfügung. Deshalb verwendet der Modus `--avx` dort eine
portable Fallback-Implementierung, die die vier Strahlen nacheinander skalar
berechnet. Es findet auf diesem System also keine echte Hardware-
Vektorisierung statt.

Die nahezu gleiche Laufzeit zeigt daher vor allem, dass beide Varianten
funktional gleich arbeiten. Der gemessene Wert von 0.976x ist kein echter
AVX2-Speedup, sondern nur der Vergleich zwischen der normalen skalaren
Ausführung und dem Fallback-Packet-Modus. Für eine Aussage über die tatsächliche
Beschleunigung muss die Messung auf einem x86-64-Prozessor mit AVX2-
Unterstützung wiederholt werden. Beide Varianten lieferten hier 230400
Primärstrahlen und 9647480640 Dreieckstests.
