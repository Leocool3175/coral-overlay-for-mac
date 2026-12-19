# Coral Overlay

Una tabella dentro Minecraft con le statistiche BedWars di CoralMC di chi è nella tua partita: livello, FKDR, percentuale di vittorie e altre dodici colonne.

Questo è il sorgente della DLL. Funziona su Windows a 64 bit con:

- Minecraft 1.7.10 e 1.8.9;
- dalla 1.14.4 in poi, vanilla, Fabric, Quilt e NeoForge dalla 1.20.5.

Dalla 1.14.4 in poi il supporto è nuovo: è stato provato fuori dal gioco, con classi finte che usano i nomi veri di ogni versione. Se qualcosa non va, scrivilo su Discord e allega `%LOCALAPPDATA%\CoralOverlay\overlay.log`.

Non funzionano le versioni dalla 1.9 alla 1.14.3, Forge dalla 1.14.4 alla 1.20.4 e Bedrock. L'overlay disegna in OpenGL: se Minecraft usa Vulkan, predefinito dalla 26.4, scegli Opzioni video > API grafica > Preferisci OpenGL e riavvia il gioco.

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
- `game` trova le classi di Minecraft con JVMTI e legge la tab list su 1.7.10 e 1.8.9, `modern` fa lo stesso dalla 1.14.4.
- `mappings` traduce i nomi delle classi. Al primo avvio scarica quelli della tua versione da Mojang e li salva in `%LOCALAPPDATA%\CoralOverlay`. Dalla 26.1 non servono.
- `name_tag` ricava grado e colore da come il server scrive i nomi.
- `coral_stats` chiede le statistiche a `https://www.coralmc.it/api/v1/stats/bedwars/<nome>`.
- `overlay`, `menu` e `draw` disegnano tabella e menu in OpenGL, con uno shader dalla 1.17.
- `config` salva le impostazioni in `%LOCALAPPDATA%\CoralOverlay\config.txt`.

## Licenza

MIT, vedi [LICENSE](LICENSE). Gli header in `include/` vengono da OpenJDK e mantengono la loro licenza, GPL 2 con Classpath Exception.

## Contatti

by @9u70 on discord, [entra nel server](https://discord.gg/FmuA6Gy36y).

Progetto indipendente, non affiliato a CoralMC, Mojang o Microsoft.
