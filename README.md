# Coral Overlay

Una tabella dentro Minecraft con le statistiche BedWars di CoralMC di chi è nella tua partita: livello, FKDR, percentuale di vittorie e altre dodici colonne.

Questo è il sorgente della DLL. Funziona con Minecraft 1.8.9 e 1.7.10 su Windows a 64 bit.

## Comandi

- `F6` mostra e nasconde la tabella. Il tasto si cambia dal menu.
- `.` apre il menu, dove scegli colonne, colori, soglie e grandezza.
- Generale > Togli scarica la DLL e lascia aperto il gioco.

## Compilare

Serve Visual Studio 2026 con lo sviluppo di applicazioni desktop in C++.

```
msbuild CoralOverlay.slnx /p:Configuration=Release /p:Platform=x64
```

La DLL esce in `x64/Release/CoralOverlay.dll`.

## Come funziona

- `render_hook` sostituisce `SwapBuffers` nella tabella degli import della libreria grafica e disegna prima di ogni fotogramma.
- `game` trova le classi di Minecraft con JVMTI e legge la tab list.
- `name_tag` ricava grado e colore da come il server scrive i nomi.
- `coral_stats` chiede le statistiche a `https://www.coralmc.it/api/v1/stats/bedwars/<nome>`.
- `overlay`, `menu` e `draw` disegnano tabella e menu in OpenGL.
- `config` salva le impostazioni in `%LOCALAPPDATA%\CoralOverlay\config.txt`.

## Licenza

MIT, vedi [LICENSE](LICENSE). Gli header in `include/` vengono da OpenJDK e mantengono la loro licenza, GPL 2 con Classpath Exception.

## Contatti

by @9u70 on discord, [entra nel server](https://discord.gg/FmuA6Gy36y).

Progetto indipendente, non affiliato a CoralMC, Mojang o Microsoft.
