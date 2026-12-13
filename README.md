# brewstore

A simple **homebrew** shop for Switch 2 presented by your favourite cancer operating on jealousy and other negative stuff~

Currently recommended is a fork of [hbmenu](https://github.com/ouncebrew/ounce-hbmenu/pull/1). Works with default too...  

## Disclaimer

I am not responsible for any bricks, lost data or anything else.  
Use this tool on you own responsibility.  
Same goes for using custom repositories.  

## Installation

Brewstore works with stock kaiHEN: copy `brewstore.nro` to `sdmc:/switch/`.

With the modified HB-Menu, apps can install anywhere (by default
`sdmc:/brewstore/apps`) and brewstore adds them to hbmenu through
`sdmc:/switch/shortcuts.txt`. If you switch back to the stock hbmenu, apps
installed outside `sdmc:/switch` are hidden; reinstall them to move them.

To use the modified HB-Menu:

- Grab the modified HB-Menu
  - https://github.com/HerXayah/brewstore-repo/releases/download/main/hbmenu.nro
- Replace the original `hbmenu.nro` in your kaiHEN directory on PC
- Put `brewloader.nro` into programs in your kaiHEN directory on PC
- Load up kaiHEN
- Version string should say ``v1337.69420.l33t``
- Boot up kaiHEN
- Profit!

## Update?

Brewstore downloads the catalogs again by itself when you open it and the last
download is 7 hours 30 minutes old or more (`sdmc:/brewstore/cache/catalog.updated`).
To refresh right away:

- Press X in brewstore
- Select ``Refresh catalogs``
- Wait till its done

The X menu also switches the **Sort order** and **Category** filter (All, Utilities, Applications, Games, System; manifest values `UTI`, `APP`, `GAME`, `SYS`).

## Shared libraries

Dynamically linked apps need shared libraries in their own folder or in
`sdmc:/kaihen/lib`. kaiHEN's release ships its own there (listed in
`sdmc:/kaihen/system.json`); brewstore never overwrites or removes those.
Other libraries, such as drako3d, are packages in the store: installing an app
installs the libraries it needs, and removing the last app that uses a library
removes the library too.

The **Used by apps** entry in a library's X menu lists the installed apps that
need it.

## kaiHEN updates

The store has kaiHEN's own pieces as packages:

- **kaiHEN shared libraries**: `sdmc:/kaihen/lib` and `system.json`
- **kaiHEN**: RO, HEN, the game loader, the libraries and OunceShell (hbmenu is kept)
- **okaiHEN**: okaiHEN's RO and HEN in `sdmc:/kaihen/bin`
- **hbmenu (official)**: the stock ounce-hbmenu from the latest kaiHEN release

They only update the SD card. The PC launcher copies its own kaiHEN to the SD
card every time it runs and keeps `bootstrap.bin` on the PC, so update the
kaiHEN folder on your PC as well. Brewstore asks before installing kaiHEN or
okaiHEN; pick **Don't remind me** to skip that warning from then on.
Brewstore never uninstalls these.

## Settings

- **Be able to do (potentially) dangerous shite**: install downloads whose
  SHA-256 doesn't match the catalog, and remove libraries that installed apps
  still need.
- **Button theme**: Palestine flag by default, Trans flag second.
- **Logging mode**: off by default. When on, brewstore logs everything it does
  to `sdmc:/kaihen/logs/brewstore.log`: button presses and screens, catalog
  refreshes, every HTTPS request with connect/response timings and slow reads,
  downloads, installs, uninstalls and status messages. The previous log is
  kept as `brewstore.log.old` once a log passes 8 MiB.
- Bottom left shows which hbmenu brewstore found: `clownce` (the modified
  HB-Menu) or `official`.

## Dev?

- Head over to [brewstore-repo](https://github.com/HerXayah/brewstore-repo) to add your app!

## Build

```sh
export DEVKITPRO=/opt/devkitpro
make -j4
```

It will compile as brewstore.nro.  
Use the netloader to copy it to the System.  

```text
sdmc:/switch/brewstore.nro
```

## Default catalog

On first launch, `repos.json` is created with:

```text
https://raw.githubusercontent.com/HerXayah/brewstore-repo/main/catalog.json
```

`catalog.json` is a generated, fully resolved catalogue: each package has a
direct HTTPS `download_url` and a SHA-256. Brewstore no longer needs to resolve
GitHub releases on the console.

Existing installs that still have the old
`.../main/packages.json` default are migrated in place on startup. The old
`packages.json` format (including `include` indexes) is no longer read: every
repository must serve a `catalog.json` catalogue.

Each source package still lives under `packages/<name>/manifest.json` in
[brewstore-repo](https://github.com/HerXayah/brewstore-repo), which generates
`catalog.json` from them.

`tools/catalog_lint` runs brewstore's own catalogue parser on a `catalog.json`
and lists every entry the console would skip (`make -C tools`, then
`tools/catalog_lint catalog.json`). brewstore-repo's CI runs it before
publishing the catalogue.

## Credits

- Native kaiHEN hot-reload flow and protocol integration: based on [ouncebrew/kaihen-updater](https://github.com/ouncebrew/kaihen-updater) and [ouncebrew/kaihen](https://github.com/ouncebrew/kaihen) ([PR #65](https://github.com/ouncebrew/kaihen/pull/65)).
- Live plugin load/reload API: [Malev0](https://github.com/Malev0) and [ouncebrew/kaihen](https://github.com/ouncebrew/kaihen) ([PR #63](https://github.com/ouncebrew/kaihen/pull/63)).

## License

GNU General Public License v3.0. See [LICENSE](LICENSE).
