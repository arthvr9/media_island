# media island

uma ilhazinha no topo da tela mostrando o que tá tocando, no estilo da dynamic island. lê qualquer player via mpris (spotify, firefox, vlc...), expande no hover e dá pra arrastar entre monitores.

<video src="assets/motion.mp4" controls width="600"></video>

## build

precisa de `qt6-base-dev`, `libxcb1-dev`, `libxcb-shape0-dev`, `cmake` e `pkg-config`. feito pra x11 (xfce).

```
cmake -B build
cmake --build build
./build/media-island
```

pra abrir junto com o sistema:

```
cmake --install build
```
