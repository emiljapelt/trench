open Helpers
open Absyn
open ProgramRep

let dir = ref ""
let stack_size = ref 0
let size_limit = ref 0
let team_libraries : string option StringMap.t ref = ref StringMap.empty
let team_system_libraries : string option StringMap.t ref = ref StringMap.empty
let shared_library : string option ref = ref None
let system_library : string option ref = ref None
let compilation_cache : (typ * instruction list) IntMap.t ref = ref IntMap.empty
let event_templates : (event_template * int) StringMap.t ref = ref StringMap.empty
let events : identifier ref = ref(Const("", Expr(Null,0)))
let tile_templates : (tile_template * int) StringMap.t ref = ref StringMap.empty
let tiles : identifier ref = ref(Const("", Expr(Null,0)))
let properties : (field_prop * int) StringMap.t ref = ref StringMap.empty
let resources : (resource_info * int) StringMap.t ref = ref StringMap.empty
let features = ref StringSet.empty
let auto_resize = ref true
let map_width = ref (-1)
let map_height = ref (-1)

(* TODO: I think this is not needed, so remove it *)
open Trg
let settings : trg_wrapper ref = ref { value = TRGObject StringMap.empty ; path = [] };