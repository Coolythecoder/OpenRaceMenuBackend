# OpenRaceMenuBackend optional compatibility masters

Install the **main backend** and the OpenRaceMenu 1.0.1 interface first. Install this add-on at the same Data level through your mod manager.

Use this package only when a save needs the old quest forms, a mod lists one of the filenames as a master, or you want the node-scale quest. OBody NG 5.3.0 obtains its BodyMorph API from the main backend.

| Plugin | Contents |
| --- | --- |
| `RaceMenu.esp` | Menu quest, player alias, hair palette entry and light |
| `RaceMenuPlugin.esp` | Node-scale quest and player alias |

Keep the matching SEQ file for each enabled plugin. Both ESPs are full plugins. Keep the same enabled plugins in the same order when upgrading an existing save. For a new setup, enable the required plugins before their dependents. Never rename, compact or convert them to light plugins.

These independently generated forms cover selected references. Check the main package documentation for the form IDs and limitations. Do not combine these files with the original RaceMenu package, its scripts, its original `skee64.dll` or a repacked `RaceMenu.bsa`.

To roll back, restore the earlier mod set, plugin order and matching pre-upgrade `.ess` and `.skse` files. Avoid removing a required master from an existing playthrough.
