open Helpers
open Absyn
open ProgramRep

type compiler_notes = {
  mutable dir: string;
  mutable stack_size: int;
  mutable size_limit: int;
  mutable team_libraries: string option StringMap.t; (* Also should be absyn *)
  mutable team_system_libraries: string option StringMap.t; (* Also should be absyn *)
  mutable shared_library: string option; (* Not the right location... ? Also should be absyn *) 
  mutable system_library: string option; (* Not the right location... ? Also should be absyn *) 
  mutable compilation_cache : (typ * instruction list) IntMap.t;
  
  mutable event_templates : (event_template * int) StringMap.t;
  mutable events : identifier;
  mutable tile_templates : (tile_template * int) StringMap.t;
  mutable tiles : identifier;
  mutable properties : (field_prop * int) StringMap.t;
  mutable resources : int StringMap.t  (* TODO: just id for now, initial and max value might be better handled else were? in an initialzer script? *)
}

let compiler_notes = {
  dir = "";
  size_limit = 0;
  stack_size = 0;
  team_libraries = StringMap.empty;
  team_system_libraries = StringMap.empty;
  shared_library = None;
  system_library = None;
  compilation_cache = IntMap.empty;
  
  event_templates = StringMap.empty;
  events = Const("", Expr(Null,0));
  tile_templates = StringMap.empty;
  tiles = Const("", Expr(Null,0));
  properties = StringMap.empty;
  resources = StringMap.empty;
}