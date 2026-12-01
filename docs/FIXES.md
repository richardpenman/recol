# Fixes for the original game's bugs

reCol's C does what the original does, call for call: the bugs too. A few well-known ones (from the
Civilization wiki's "Bugs (Col)" page) turned out to be plain mistakes in the code; reCol fixes
them. They are on by default. `RECOL_FIXES` chooses:

- `RECOL_FIXES=none`: the original's behaviour. The tests and the verification against the
  original (`RECOL_VERIFY`) use this.
- `RECOL_FIXES=all` (the default), or a comma-separated list of the names below.

| Name | The bug | The cause | The fix |
| --- | --- | --- | --- |
| `random` | Long streaks of won or lost battles | `random_reseed` (numbers.c) reseeds `rand()` from the BIOS clock before nearly every random event (combat, visits, rumours, the colonies' turns, the King...). The first `rand()` after `srand(seed)` moves by only about 3 in 32,768 per tick (18.2 a second), so events close in time get nearly the same number. | The clock seeds the numbers once and they run on. A fixed seed given in between (`random_seed`: a colony's layout, a village's teaching) is undone by the next reseed, which puts back the numbers as they were. Unlike the patch to `VICEROY.EXE` known since 2004 (which makes `srand` do nothing), maps stay random and colony screens and villages don't change from visit to visit. |
| `tribe` | Arawak villages turn into Aztec or Inca cities (with their treasure); colony names corrupted ("New Amsterdam" → "New Amsterdad") | A brave refused food raises the tribe's alarm toward its own nation number instead of the European nation's (diplomacy_meetings.c). The write lands past the alarm table in the next tribe's record: for the Aztecs, on the Arawaks' level (2 draws as Aztec, 3 or more as Inca) and flags; for the Tupi, on characters 12-13 of colony 0's name, where the clamp to 100 writes a `d`. | The alarm goes to the European nation. (Games already damaged stay damaged.) |
| `distillery` | Any number of colonists can work in the distillery (the rum building) | The "at most three per building" test is `job > 9`; the distiller is job 9, the first building job (colony_screen_jobs.c). | `job >= 9`. |
| `demotion` | A losing attacker (dragoons, soldiers, cavalry...) is sometimes destroyed instead of demoted | The attacker is lifted off the map (to 254,254) before the battle; when it loses, the "at sea?" check reads the terrain there, about 15 KB past the map, and an attacker whose byte looks like ocean is destroyed (combat_losses.c). | The check reads the tile it attacked from. |
| `privateer` | A colony with a privateer docked in it can be attacked in peace, without war | The "privateers fight without declaring" rule tests only the first unit of the defending stack (unit_try_move.c; the AI's choice of targets in ai_unit_plan.c the same). | Not when the privateer is in a colony. |
| `pioneer` | A pioneer's road or plowing finishes at once ("pre-charged") | The turns of work belong to the unit, not the job: abandoning a job, moving and starting another carries them over; two pioneers on a forest carry the clearing over to plowing. | A new plow or road order starts from nothing; clearing a forest starts the other pioneers plowing it again. |
| `path` | Long routes cost rivers wrongly | In the long-route fallback (path_finding.c, `nearest_step`), misplaced brackets make every east-west step cost 1, river or not. | The brackets as in the rest of the file. |

Not fixed (bigger changes, or the design): passengers hopping between ships (units aren't linked to
their ship), unmet nations attacking at sea (contact is only made on land), seeing an AI unit's
move without vision (a tile keeps the last occupant's nation), and the AI's armies gathering
around strong colonies.
