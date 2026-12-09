# Grand-mère: research and measurements

These are my working documents. They are written in French for now. If you read French, start with the
paper; if not, the code comments and the SPICE scripts are still readable, and you are welcome to
ask questions in an [issue](https://github.com/analogue-touch/grandmere/issues).

| File | What it is |
|---|---|
| [recherche.md](recherche.md) | The research paper: what is known about the original instrument, where each number in the plugin comes from, what I measured, and what I'm still unsure about. |
| [releve-vco.md](releve-vco.md) | Notes on the oscillator circuit, read off the factory schematics (beta 0.5 and later). |
| [spice/](spice/) | The SPICE simulations (ngspice 47, driven from Python) of the oscillator, mixer, filter, envelope and VCA. They are what the plugin's circuits are checked against. |
| [schemas/](schemas/) | Plots made from those simulations. |

The paper and the notes quote the names of the original makers and models, because that is the
subject of the research. Those names belong to their owners, and this project is not affiliated with
them.
