open Exceptions
open Trg
open ToProgramRep
open ProgramRep
open Absyn
(*open Resources*)
open Helpers
open Builtins

(* TODO: Split into compile.ml and load.ml *)

let check_path path extensions =
  try (
    if not(Sys.file_exists path) then raise_failure ("File does not exist: " ^ path)
    else if not(extensions |> List.exists (fun ext -> String.ends_with ~suffix:ext path)) then raise_failure "Invalid file extension"
    else ()
  ) with
  | ex -> raise ex


let get_line ls l = match List.nth_opt ls (l-1) with
  | None -> ""
  | Some ln -> Printf.sprintf "%i | %s\n" l ln

let read_file path =
  let file = open_in path in
  let content = really_input_string (file) (in_channel_length file) in
  let () = close_in_noerr file in
  content

let compress_path path =
  let rec compress parts acc =
    match parts with
    | [] -> List.rev acc
    | h::t when h = "." -> compress t (acc)
    | _::h2::t when h2 = ".." -> compress t acc
    | h::t -> compress t (h::acc) 
  in
  String.concat "/" (compress (String.split_on_char '/' path) [])

let total_path path =
  if path.[0] = '.' then Sys.getcwd () ^ "/" ^ path
  else path

let complete_path base path = compress_path (if path.[0] = '.' then (String.sub base 0 ((String.rindex base '/')+1) ^ path) else path)

(* If the path is relative, change it to be relative to game files directory *)
let fix_path file = 
  if (Filename.is_relative file) then Filename.concat Notes.compiler_notes.dir file
  else file

let format_failure f = match f with
  | Failure(Some path,None,msg) -> Printf.sprintf "In %s: %s\n" path msg
  | Failure(Some path, Some line, msg) -> (
    let msg = Printf.sprintf "%s in %s" msg path in
    let details = 
        let line_msg = Printf.sprintf ", line %i: \n" line in
        let lines = String.split_on_char '\n' (path |> fix_path |> read_file) in
        let printer = get_line lines in 
        let is_first_line = line = 1 in
        let is_last_line = line = List.length lines in
        line_msg ^ match is_first_line, is_last_line with
        | true, true   -> printer 1
        | true, false  -> printer 1 ^ printer 2
        | false, true  -> printer (line-1) ^ printer line
        | false, false -> printer (line-1) ^ printer line ^ printer (line+1)
      in
      msg ^ details
  ) 
  | Failure(_,_,msg) -> msg ^ "\n"
  | _ -> "Uncaught error!"

let get_map_size map = match map with
  | EmptyMap(x,y)
  | FileMap(_,(x,y)) -> (x,y)

(* TODO: Consider if trm should only exist in the compiler, and the map should be send over as indecies in the tile_templates *)
let check_map map = match map with
  | EmptyMap (x,y) -> if x > 0 || y > 0 then map else raise_failure "Map size cannot be negative"
  | FileMap(path, _) -> 
    check_path path [".trm"] ;
    let map_string = read_file path |> String.trim in
    match String.split_on_char '\n' map_string with
    | [] | [""] -> raise_failure "Empty map file"
    | l::ls as lines -> (
      let x = String.length l in
      if not(ls |> List.for_all (fun line -> String.length line = x)) then raise_failure "Not all map lines were the same length"
      else FileMap(String.concat "" lines, (x, List.length lines))
    )

let load_mode tw = match tw.value with
  | TRGInt i -> i
  | TRGString "inf" -> 0
  | _ -> expected "mode to be an int or \"inf\"" tw

let load_viewport tw = match tw.value with
  | TRGArray[TRGInt w; TRGInt h] -> (w,h) 
  | _ -> expected "viewport to be an array of two ints" tw

let load_seed tw = match tw.value with
  | TRGInt i -> Random.init i ; Some i
  | TRGNull -> Random.self_init () ; Some (Random.int_in_range ~min:Int.min_int ~max:Int.max_int)
  | _ -> expected "seed to be an int" tw

let load_map tw =
  let map = (match tw.value with
    | TRGArray[TRGInt w; TRGInt h] -> EmptyMap(w,h)
    | TRGString path -> FileMap(fix_path path, (-1,-1))
    | _ -> expected "map to be a string or an array of two ints" tw
  ) |> check_map
  in
  Flags.set_map_size (get_map_size map); map

let load_time_scale tw = 
  let scale = match tw.value with
    | TRGFloat f -> f
    | TRGInt i -> float_of_int i
    | _ -> expected "timescale to be an int or float" tw
  in
  if scale >= 0.0 then scale else expected "timescale to be non-negative" tw

let load_feature_strings strs =
  let rec aux strs acc = match strs with
    | [] -> acc
    | h::t -> 
      if h = "*" then aux t (StringSet.diff Features.all_features Features.non_default_features)
      else if String.starts_with ~prefix:"-" h then aux t StringSet.(acc |> remove (String.sub h 1 (String.length h - 1)))
      else aux t StringSet.(acc |> add h)
        
  in
  aux strs StringSet.empty

let load_features tw = match tw.value with
  | TRGBool true -> Features.all_features
  | TRGBool false -> StringSet.empty
  | TRGArray _ -> tw |> filter is_string |> map load_string |> load_feature_strings
  | _ -> expected "a feature set" tw

(* relevant after the rework? *)
let load_themes tw = match tw.value with
  | TRGBool true -> Themes.all_themes
  | TRGBool false -> StringSet.empty
  | TRGArray _ -> tw |> filter is_string |> map load_string |> StringSet.of_list
  | _ -> expected "a theme set" tw

(* Load which resources actually exist from trg *)
(* Likely only doable when trg library is implemented... *)
let load_resource_info tw = match tw.value with
  | TRGArray[TRGInt init; TRGInt max] -> (init, max)
  | TRGInt i -> (i, -1)
  | _ -> expected ("resource to be an int or an array of two ints") tw

(* TODO: duplicate check *)
let load_resources o = o |> map load_string |> List.mapi (fun i name -> (name, i)) |> StringMap.of_list

let load_color tw = match tw.value with
  | TRGArray[TRGInt r; TRGInt g; TRGInt b] -> 
    let rgb_value v = 
      if 0 <= v && v <= 255 then v
      else raise_failure ("Not a valid RGB value: "^string_of_int v)
    in
    (rgb_value r, rgb_value g, rgb_value b)
  | _ -> expected "an RGB color" tw

let load_coordinate tw = match tw.value with 
  | TRGArray[TRGInt x; TRGInt y] -> (x,y)
  | _ -> expected "a coordinate" tw

let load_files = filter is_string >> map load_string
  
let compute_origin name player team = 
    let result = (fst player + fst team, snd player + snd team) in
    if (
      0 <= fst result && fst result < (Flags.compile_flags.map_width) &&
      0 <= snd result && snd result < (Flags.compile_flags.map_height)
    ) then result
    else raise_failure ("'" ^ name ^ "' would spawn outside the map ")

let load_player team_id team_origin player =
  let name = player |> entry "name" |> load_string in
  let origin = player |> entry "origin" |> default (TRGArray[TRGInt 0; TRGInt 0]) |> load_coordinate in
  PI {
    team = team_id;
    name = name;
    origin = compute_origin name origin team_origin;
    files = player |> entry "files" |> load_files
  }

let load_players team_id team_origin = Trg.map (load_player team_id team_origin)
let load_team id team = 
  let origin = team |> entry "origin" |> load_coordinate in
  TI {
    name = team |> entry "name" |> load_string;
    color = team |> entry "color" |> load_color;
    origin = origin;
    players = team |> entry "players" |> load_players id origin;
    system_library = team |> entry "system_library" |> optional_load load_string;
    library = team |> entry "library" |> optional_load load_string;
  }

let load_teams tw = 
  let teams = match tw.value with
    | TRGArray [] -> raise_failure "There must exist atleast one team"
    | TRGArray _ -> tw |> mapi load_team
    | _ -> expected "an array of team definitions" tw
  in
  Notes.compiler_notes.team_system_libraries <- StringMap.of_list (List.map (fun (TI team) -> (team.name, team.system_library)) teams); 
  Notes.compiler_notes.team_libraries <- StringMap.of_list (List.map (fun (TI team) -> (team.name, team.library)) teams); 
  teams

let load_settings t =
  let rec aux p t = match t with
  | TRGObject o -> o |> StringMap.to_list |> List.map (fun (k,v) -> aux (k::p) v) |> List.flatten
  | _ -> [p, t]
  in aux [] t.value 
    |> List.filter (snd >> wrap >> is_int)
    |> List.map (fun (p,v) -> (p |> List.rev |> String.concat ".", v |> wrap |> load_int))

let load_feed_width tw = match tw.value with
  | TRGInt i when i >= 0 -> i
  | _ -> expected "feed_width to be a non-negative int" tw

let load_event_type o = match o.value with
  | TRGString "stateless"
  | TRGInt 0 -> 0
  | TRGString "stateful"
  | TRGInt 1 -> 1
  | TRGString "shared" -> 2
  | _ -> expected "stateless/stateful/shared" o

let load_type o = match o.value with
  | TRGString "int" -> T_Int
  | TRGString "dir" -> T_Dir
  | TRGString "field" -> T_Field
  | TRGString "resource" -> T_Resource
  | _ -> expected "an atomic type name" o

let load_event_arguments o = mapo (fun (name, typ) -> (name, load_type(typ))) o

let load_event_template (name, o) : event_template = 
  ET {
    name = name;
    path = o |> entry "path" |> load_string;
    event_type = o |> entry "type" |> default (TRGString "stateless") |> load_event_type;
    event_kind = o |> entry "kind" |> default (TRGInt 0) |> load_int;
    arguments = o |> entry "args" |> default (TRGObject StringMap.empty) |> load_event_arguments;
  }

let load_event_templates o : event_template list = mapo load_event_template o

let load_properties_value o =
  let props = o |> filter is_string |> map load_string in
  match List.filter (fun name -> not(StringMap.mem name Notes.compiler_notes.properties)) props with
  | [] -> List.fold_left (fun acc p -> Int.logor acc (StringMap.find p Notes.compiler_notes.properties |> snd)) 0 props
  | nomatch -> expected ("a list of defined property names, but found: " ^ String.concat ", " nomatch) o

let load_connector_properties_value o =
  let props = o |> filter is_string |> map load_string in
  let value = load_properties_value o in
  if List.for_all (fun name -> match StringMap.find name Notes.compiler_notes.properties with
    | (StaticProperty,_) -> true | _ -> false
    ) props
  then value else expected "names of static properties" o

let load_symbol o = match o.value with
  | TRGInt i -> Symbol i
  | TRGString s -> Symbol(String.get s 0 |> Char.code)
  | TRGArray _ -> Connector(load_connector_properties_value o)
  | _ -> expected "an int, a character or a list of properties" o

let load_symbol_modifier o = match o.value with
  | TRGNull -> 0
  | TRGString s -> (match String.lowercase_ascii s with
    | "bold" -> 1
    | "slim" -> 2
    | "italic" -> 3
    | "underline" -> 4
    | _ -> expected "a valid symbol modifier" o
  )
  | _ -> expected "a string" o

(* TODO: Consider checking for arguments *)
let load_event_reference o = match o.value with
  | TRGString event when StringMap.mem event Notes.compiler_notes.event_templates -> event
  | _ -> expected "an event name" o

let load_event_reference_list o =
  o |> filter is_string |> map load_event_reference

let load_tile_template (name, o) : tile_template = TT {
  name = name;
  symbol = o |> entry "symbol" |> default (TRGInt 0) |> load_symbol;
  trm = o |> entry "trm" |> default (TRGString "\x00") |> load_string |> (fun str -> String.get str 0); (* default, null *)
  foreground = o |> entry "foreground" |> optional_load load_color;
  background = o |> entry "background" |> optional_load load_color;
  properties = o |> entry "properties" |> default (TRGArray []) |> load_properties_value;
  transparent_properties = o |> entry "transparent_properties" |> default (TRGBool false) |> load_bool;
  symbol_modifier = o |> entry "symbol_modifier" |> load_symbol_modifier;
  enter_events = o |> entry "enter" |> default (TRGArray []) |>  load_event_reference_list;
  exit_events = o |> entry "exit" |> default (TRGArray []) |> load_event_reference_list; 
}

let load_tile_templates o : tile_template list = mapo load_tile_template o

(* Validations are needed *)
let load_property (name, o) = (name, match o.value with
  | TRGNull -> StaticProperty
  | TRGString s -> ComputedProperty s
  | TRGArray _ -> CompoundProperty (StringSet.of_list(o |> filter is_string |> map load_string))
  | _ -> expected "a valid property definition" o
)

let load_properties o = mapo load_property o

let property_bit props =
  List.fold_left (fun (i,res) (n,p) -> match p with
    | CompoundProperty _ -> (i, (n,(p,0))::res)
    | _ -> (i+1, (n,(p,Int.shift_left 1 i))::res)
  ) (0,[]) props |> snd
  
let load_player_events o = PES {
  shared_start_turn = o |> entry "shared_start_turn" |> default (TRGArray []) |> load_event_reference_list;
  start_turn = o |> entry "start_turn" |> default (TRGArray []) |> load_event_reference_list;
  end_turn = o |> entry "end_turn" |> default (TRGArray []) |> load_event_reference_list;
  shared_end_turn = o |> entry "shared_end_turn" |> default (TRGArray []) |> load_event_reference_list;
}

let load_game o : game_setup = 
  Flags.set_auto_resize (o |> entry "auto_resize" |> default (TRGBool true) |> load_bool);
  Flags.set_features (o |> entry "features" |> default (TRGBool false) |> load_features);
  Flags.set_themes (o |> entry "themes" |> default (TRGBool false) |> load_themes);
  Flags.set_settings (o |> entry "settings" |> default (TRGObject StringMap.empty));

  let properties = o |> entry "properties" |> load_properties in
  let property_map = properties |> property_bit |> StringMap.of_list in

  let resources = o |> entry "resources" |> load_resources in

  Notes.compiler_notes.properties <- property_map;
  Notes.compiler_notes.resources <- resources;
  Notes.compiler_notes.system_library <- o |> entry "system_library" |> optional_load load_string;
  Notes.compiler_notes.shared_library <- o |> entry "library" |> optional_load load_string;
  Notes.compiler_notes.size_limit <- o |> entry "program_size_limit" |> default (TRGInt (-1)) |> load_int;
  Notes.compiler_notes.stack_size <- o |> entry "stack_size" |> default (TRGInt 1000) |> load_int;
  
  let event_templates = o |> entry "events" |> load_event_templates in
  Notes.compiler_notes.event_templates <- event_templates |> List.mapi (fun i ((ET e) as et) -> (e.name, (et, i))) |> StringMap.of_list ;
  Notes.compiler_notes.events <- Const("event", Expr(StructureLiteral(List.mapi (fun i (ET e) -> StructureElement(Some e.name, Expr(Int i,0))) event_templates),0));

  let tile_templates = o |> entry "tiles" |> default (TRGObject StringMap.empty) |> load_tile_templates in
  Notes.compiler_notes.tile_templates <- tile_templates |> List.mapi (fun i ((TT t) as tt) -> (t.name, (tt, i))) |> StringMap.of_list ;
  Notes.compiler_notes.tiles <- Const("tile", Expr(StructureLiteral(List.mapi (fun i (TT t) -> StructureElement(Some t.name, Expr(Int i,0))) tile_templates),0));


  GS {
    teams = o |> entry "teams" |> load_teams;
    resources = ();
    actions = o |> entry "actions" |> default (TRGInt 1) |> load_int;
    steps = o |> entry "steps" |> default (TRGInt 100) |> load_int;
    mode = o |> entry "mode" |> default (TRGInt 0) |> load_mode;
    nuke = o |> entry "nuke" |> default (TRGInt 0) |> load_int; (* Remove??? *)
    exec_mode = DefaultExec;
    seed = o |> entry "seed" |> load_seed;
    time_scale = o |> entry "time_scale" |> default (TRGFloat 1.0) |> load_time_scale;
    map = o |> entry "map" |> load_map;
    setting_overwrites = load_settings Flags.compile_flags.settings;
    debug = o |> entry "debug" |> default (TRGBool false) |> load_bool;
    viewport = o |> entry "viewport" |> default (TRGArray[TRGInt 20; TRGInt 20]) |> load_viewport;
    auto_start = o |> entry "auto_start" |> default (TRGBool true) |> load_bool;
    feed_width = o |> entry "feed_width" |> default (TRGInt 16) |> load_feed_width;
    feed = o |> entry "feed" |> default (TRGBool true) |> load_bool;
    event_templates = event_templates;
    tile_templates = tile_templates;
    player_events = o |> entry "player_events" |> default (TRGObject StringMap.empty) |> load_player_events;
  }

let parse parser lexer from str =
  try (
    let lexbuf = Lexing.from_string str in
    try 
      parser (lexer from) lexbuf
    with
    | Failure(None,None,m) -> raise (Failure(Some from,Some(lexbuf.lex_curr_p.pos_lnum),m))
    | Failure(p,l,m) -> raise (Failure(p,l,m))
    | _ -> raise (Failure(Some from, Some(lexbuf.lex_curr_p.pos_lnum), "Syntax error")) 
  )
  with 
  | Failure(None,ln,msg) -> raise (Failure(Some from, ln, msg))
  | Failure _ as f -> raise f
  (*| _ -> raise (Failure(Some path, None, "Parser error"))*)

let parse_file parser lexer path =
  let path = (compress_path (total_path path)) in
  try (
    parse parser lexer path (read_file path)
  )
  with 
  | Failure(None,ln,msg) -> raise (Failure(Some path,ln,msg))
  | Failure _ as f -> raise f
  (*| _ -> raise (Failure(Some path, None, "Parser error"))*)

let instructions_to_int_array program = 
  let size_limit = Notes.compiler_notes.size_limit in
  let program = program_to_int_list program in
  if size_limit > 0 && List.length program - 1 > size_limit then raise_failure ("Program too large: " ^ string_of_int size_limit ^ " < " ^ string_of_int (List.length program - 1))
  else List.length program :: program |> Array.of_list

type compiled_player_info = {
  team: int;
  name: string;
  position: int * int;
  file: string;
  extra_files_count: int;
  extra_files: string array;
}

type compiled_event_template = {
  name: string;
  program: int array;
  event_kind: int;
  event_type: int;
  args_size: int;
}

type compiled_tile_template = {
  trm: char;
  foreground: (int*int*int) option;
  background: (int*int*int) option;
  properties: int;
  transparent_properties: bool;
  symbol_modifier: int;
  symbol: symbol;
  enter_events: int array * int;
  exit_events: int array * int;
}

type compiled_player_events = {
    shared_start_turn: int array * int;
    shared_end_turn: int array * int;
    start_turn: int array * int;
    end_turn: int array * int;
}

type compiled_game_file = {
  actions: int;
  steps: int;
  mode: int;
  nuke: int;
  map: map;
  player_count: int;
  player_info: compiled_player_info array;
  team_count: int;
  teams: (string * (int*int*int) * int) array;
  exec_mode: exec_mode;
  resource_count: int;
  seed: int option;
  time_scale: float;
  settings_count: int;
  settings: setting array;
  debug: bool;
  viewport: int * int;
  auto_start: bool;
  feed_width: int;
  feed: bool;
  event_template_count: int;
  event_templates: compiled_event_template array;
  computed_field_property_count: int;
  computed_field_properties: (int * int array) array;
  tile_template_count: int;
  tile_templates: compiled_tile_template array;
  player_events: compiled_player_events; (* TODO: Consider: Is a single init script better? It can setup other events and tiles... *)
}

let empty_file = File([],0)  (* Not a good solution *)

let compile_program path state = 
  try
    let File(program, i) = (match path with
      | None -> empty_file
      | Some path -> 
        let path = fix_path path in
        check_path path [".tr"] ;
        parse_file Tr_parser.main Tr_lexer.start path
    ) 
    in 
    compile_stmts {state with labels = available_labels (Stmt(Block program, i))} program
  with
  | Failure(None,ln,msg) -> raise (Failure(path, ln, msg))
  | e -> raise e

let segment_map seqs l = 
  let rec aux seqs l acc = match seqs, l with
  | (f,i)::s, h::t -> 
    if i <= 0 
    then aux s l acc 
    else aux ((f,i-1) :: s) t (f h :: acc)
  | _,_ -> acc
  in
  aux seqs l [] |> List.rev

(* TODO *)
(* Consider some caching 
  - Requires non-mutating const funcs (maybe seperate const cache?)
*)

let event_creation_functions () = 
  Const("create_event", Expr(StructureLiteral(
    Notes.compiler_notes.event_templates |> StringMap.mapi (fun name (ET e, index) -> 
      let args = List.map (fun (name,typ) -> (TE_Type typ, name)) e.arguments in
      (*let args_size = List.fold_left (fun acc (_,t) -> acc + type_size t) 0 e.arguments in*)
      StructureElement(Some name, Expr(Func{ data = (TE_Type T_Int, args, Stmt(ExprStmt(Expr(ASM(TE_Type T_Int, [Instr_Place;I(index);Instr_Place;I(-55);Instr_Place;I(1);Instr_Call]),0)),0)); closure = None; cache_key = cache_key () },0))
    ) |> StringMap.to_list |> List.map snd
  ),0))

(* TODO: Toggle all features *)
(* TODO: Include some info on available events, in a struct, saved in compiler notes *)
let compile_event_template (ET e) : compiled_event_template =
  Notes.compiler_notes.compilation_cache <- IntMap.empty;
  let syscalls = get_syscalls () in
  let arguments_type = TE_Tuple(e.arguments |> List.map (fun (name,typ) -> (TE_Type typ, Some name))) in
  let args = Const("arguments", Expr(ASM(arguments_type, [Instr_Place;I(-54);Instr_Place;I(0);Instr_Call]),0)) in
  let state = {scopes = { local = None ; global = event_creation_functions () :: args :: Notes.compiler_notes.tiles :: syscalls @ builtin_types }; size = 0; labels = StringSet.empty; break = None; continue = None; ret_type = None;} in
  let (state, instrs) = compile_program (Some(fix_path e.path)) state in
  let program = Instr_Declare :: I(state.size) :: instrs 
    |> Optimize.optimize_instruction_list 
    |> instructions_to_int_array 
  in
  {
    name = e.name;
    program = program;
    event_kind = e.event_kind;
    event_type = e.event_type;
    args_size = List.fold_left (fun acc (_,t) -> acc + type_size t) 0 e.arguments
  }

let compile_event_reference_list l =
  let array = l |> List.map (fun e -> StringMap.find e Notes.compiler_notes.event_templates |> snd) |> Array.of_list in
  (array, Array.length array)

let compile_tile_templates (TT t) : compiled_tile_template =
  {
    trm = t.trm;
    foreground = t.foreground;
    background = t.background;
    properties = t.properties;
    transparent_properties = t.transparent_properties;
    symbol_modifier = t.symbol_modifier;
    symbol = t.symbol;
    enter_events = compile_event_reference_list t.enter_events;
    exit_events = compile_event_reference_list t.exit_events;
  }
  
(* builtin types are hidden ... sometimes :(, try not to without redefining... *)
let compile_player team path =
  Notes.compiler_notes.compilation_cache <- IntMap.empty;
  let hide = remove_identifier_name in
  let show = identity in
  let syscalls = get_syscalls () in
  let team_sys_lib = StringMap.find_opt team Notes.compiler_notes.team_system_libraries |> Option.join in
  let team_lib = StringMap.find_opt team Notes.compiler_notes.team_libraries |> Option.join in

  let init_state = {scopes = { local = None ; global = event_creation_functions () :: syscalls @ builtin_types }; size = 0; labels = StringSet.empty; break = None; continue = None; ret_type = None;} in
  let builtin_size = List.length builtin_types in
  let syscalls_size = List.length syscalls in

  let (system_state, system_instrs) = compile_program Notes.compiler_notes.system_library init_state in
  let system_size = List.length system_state.scopes.global - (syscalls_size + builtin_size) in

  let (shared_state, shared_instrs) = compile_program Notes.compiler_notes.shared_library system_state in
  let shared_size = List.length shared_state.scopes.global - (system_size) in

  let (team_system_state, team_system_instrs) = compile_program team_sys_lib shared_state in
  let team_system_size = List.length team_system_state.scopes.global - (system_size + shared_size) in

  (* Also filter out hidden consts? *)
  let team_scope = segment_map [(show,team_system_size); (show,shared_size); (hide,system_size); (hide,syscalls_size); (show,builtin_size)] team_system_state.scopes.global in
  let state = {scopes = { local = None ; global = generate_initial_scope () @ team_scope }; size = team_system_state.size; labels = StringSet.empty; break = None; continue = None; ret_type = None;} in
  let (team_state, team_instrs) = compile_program team_lib state in
  let team_size = List.length team_state.scopes.global - (system_size + shared_size + team_system_size) in

  let player_scope = segment_map [(show,team_size); (hide,team_system_size); (show,shared_size); (hide,system_size); (hide,syscalls_size); (show,builtin_size)] team_state.scopes.global in
  let state = {scopes = { local = None ; global = Notes.compiler_notes.tiles :: Notes.compiler_notes.events :: player_scope }; size = team_state.size; labels = StringSet.empty; break = None; continue = None; ret_type = None;} in
  let (state, instrs) = compile_program (Some path) state in
  
  (* Declare per block instead? Decreases stack size, increases program size, Could remove state.size *)
  Instr_Declare :: I(state.size) :: (system_instrs @ shared_instrs @ team_system_instrs @ team_instrs @ instrs) |> Optimize.optimize_instruction_list

let compile_player_file path team = try (
  path
  |> compile_player team
  |> instructions_to_int_array
  |> Result.ok
) with
| Failure(None,ln,msg) -> Error(format_failure (Failure(Some path, ln, msg)))
| Failure _ as f -> Error(format_failure f)

let compile_computed_field_properties () = 
  let computed_field_properties = Notes.compiler_notes.properties |> StringMap.filter_map (fun _ (p,i) -> match p with
    | ComputedProperty expr -> Some(expr, i)
    | _ -> None
  ) |> StringMap.to_list |> Array.of_list
  in
  let state = { scopes = { local = None ; global = get_syscalls () @ builtin_types } ; size = 0; ret_type = None; continue = None; break = None; labels = StringSet.empty } in
  computed_field_properties |> Array.map (fun (n, (e,i)) ->
    let expr = parse Tr_parser.main_expression Tr_lexer.start n e in
    let (t,insts) = compile_expr state expr in
    if not(t = T_Int) then raise_failure ("property expression must be of type 'int', but '"^n^"' was of type '"^type_string t^"'")
    else (i, instructions_to_int_array insts)
  )

let compile_player_events (PES pes) = 
  {
    shared_start_turn = compile_event_reference_list pes.shared_start_turn;
    start_turn = compile_event_reference_list pes.start_turn;
    end_turn = compile_event_reference_list pes.end_turn;
    shared_end_turn = compile_event_reference_list pes.shared_end_turn;
  }

let game_setup_player (PI player) = 
  if (List.length player.files < 1) then raise_failure ("Player with no files: " ^ player.name)
  else
  {
    team = player.team;
    name = player.name;
    position = player.origin;
    file = List.hd player.files;
    extra_files_count = List.length player.files - 1;
    extra_files = List.tl player.files |> List.rev |> Array.of_list;
  }  

let team_list teams =
  List.map (fun (TI ti) -> (ti.name, ti.color, List.length ti.players)) teams
  
let player_list teams =
  teams
  |> List.map (fun (TI ti) -> ti.players)
  |> List.flatten

let format_game_setup (GS gs) = 
  let teams = gs.teams |> team_list |> Array.of_list in
  let players = player_list gs.teams in
  let computed_field_properties = compile_computed_field_properties () in
  let event_templates = List.map compile_event_template gs.event_templates |> Array.of_list in
  let tile_templates = List.map compile_tile_templates gs.tile_templates |> Array.of_list in
  
  {
    actions = gs.actions;
    steps = gs.steps;
    mode = gs.mode;
    nuke = gs.nuke;
    player_count = List.length players;
    player_info = Array.of_list (List.map game_setup_player players);
    team_count = Array.length teams;
    teams = teams;
    exec_mode = gs.exec_mode;
    resource_count = StringMap.cardinal Notes.compiler_notes.resources;
    seed = gs.seed;
    time_scale = gs.time_scale;
    map = gs.map;
    settings_count = List.length gs.setting_overwrites;
    settings = Array.of_list gs.setting_overwrites;
    debug = gs.debug;
    viewport = gs.viewport;
    auto_start = gs.auto_start;
    feed_width = gs.feed_width;
    feed = gs.feed;
    event_templates = event_templates;
    event_template_count = Array.length event_templates;
    computed_field_property_count = Array.length computed_field_properties;
    computed_field_properties = computed_field_properties;
    tile_template_count = Array.length tile_templates;
    tile_templates = tile_templates;
    player_events = compile_player_events gs.player_events;
  }

let compile_game_file path = try (
  check_path path [".trg"];
  let game_file_dir = Filename.dirname path in
  Notes.compiler_notes.dir <- game_file_dir;
  parse_file Trg_parser.main Trg_lexer.start path
  |> wrap
  |> load_game 
  |> format_game_setup
  |> Result.ok
) with
| Failure(None,ln,msg) -> Error(format_failure (Failure(Some path, ln, msg)))
| Failure _ as f -> Error(format_failure f)


let _ = Callback.register "compile_game_file" compile_game_file
let _ = Callback.register "compile_player_file" (fun path team -> compile_player_file path team)
