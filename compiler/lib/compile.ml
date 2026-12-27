open Exceptions
open Trg
open ToProgramRep
open ProgramRep
open Absyn
open Helpers
open Builtins

let format_failure f = match f with
  | Failure(Some path,None,msg) -> Printf.sprintf "In %s: %s\n" path msg
  | Failure(Some path, Some line, msg) -> (
    let msg = Printf.sprintf "%s in %s" msg path in
    let details = 
        let line_msg = Printf.sprintf ", line %i: \n" line in
        let lines = String.split_on_char '\n' (path |> (absolute !State.dir) |> read_file) in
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
  let size_limit = !State.size_limit in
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
        let path = absolute !State.dir path in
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
    !State.event_templates |> StringMap.mapi (fun name (ET e, index) -> 
      let args = List.map (fun (name,typ) -> (TE_Type typ, name)) e.arguments in
      (*let args_size = List.fold_left (fun acc (_,t) -> acc + type_size t) 0 e.arguments in*)
      StructureElement(Some name, Expr(Func{ data = (TE_Type T_Int, args, Stmt(ExprStmt(Expr(ASM(TE_Type T_Int, [Instr_Place;I(index);Instr_Place;I(-55);Instr_Place;I(1);Instr_Call]),0)),0)); closure = None; cache_key = cache_key () },0))
    ) |> StringMap.to_list |> List.map snd
  ),0))

(* TODO: Toggle all features *)
(* TODO: Include some info on available events, in a struct, saved in compiler notes *)
let compile_event_template (ET e) : compiled_event_template =
  State.compilation_cache := IntMap.empty;
  let syscalls = get_syscalls () in
  let arguments_type = TE_Tuple(e.arguments |> List.map (fun (name,typ) -> (TE_Type typ, Some name))) in
  let args = Const("arguments", Expr(ASM(arguments_type, [Instr_Place;I(-54);Instr_Place;I(0);Instr_Call]),0)) in
  let state = {scopes = { local = None ; global = event_creation_functions () :: args :: !State.tiles :: syscalls @ builtin_types }; size = 0; labels = StringSet.empty; break = None; continue = None; ret_type = None;} in
  let (state, instrs) = compile_program (Some(absolute !State.dir e.path)) state in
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
  let array = l |> List.map (fun e -> StringMap.find e !State.event_templates |> snd) |> Array.of_list in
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
  State.compilation_cache := IntMap.empty;
  let hide = remove_identifier_name in
  let show = identity in
  let syscalls = get_syscalls () in
  let team_sys_lib = StringMap.find_opt team !State.team_system_libraries |> Option.join in
  let team_lib = StringMap.find_opt team !State.team_libraries |> Option.join in

  let init_state = {scopes = { local = None ; global = event_creation_functions () :: syscalls @ builtin_types }; size = 0; labels = StringSet.empty; break = None; continue = None; ret_type = None;} in
  let builtin_size = List.length builtin_types in
  let syscalls_size = List.length syscalls in

  let (system_state, system_instrs) = compile_program !State.system_library init_state in
  let system_size = List.length system_state.scopes.global - (syscalls_size + builtin_size) in

  let (shared_state, shared_instrs) = compile_program !State.shared_library system_state in
  let shared_size = List.length shared_state.scopes.global - (system_size) in

  let (team_system_state, team_system_instrs) = compile_program team_sys_lib shared_state in
  let team_system_size = List.length team_system_state.scopes.global - (system_size + shared_size) in

  (* Also filter out hidden consts? *)
  let team_scope = segment_map [(show,team_system_size); (show,shared_size); (hide,system_size); (hide,syscalls_size); (show,builtin_size)] team_system_state.scopes.global in
  let state = {scopes = { local = None ; global = generate_initial_scope () @ team_scope }; size = team_system_state.size; labels = StringSet.empty; break = None; continue = None; ret_type = None;} in
  let (team_state, team_instrs) = compile_program team_lib state in
  let team_size = List.length team_state.scopes.global - (system_size + shared_size + team_system_size) in

  let player_scope = segment_map [(show,team_size); (hide,team_system_size); (show,shared_size); (hide,system_size); (hide,syscalls_size); (show,builtin_size)] team_state.scopes.global in
  let state = {scopes = { local = None ; global = !State.tiles :: !State.events :: player_scope }; size = team_state.size; labels = StringSet.empty; break = None; continue = None; ret_type = None;} in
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
  let computed_field_properties = !State.properties |> StringMap.filter_map (fun _ (p,i) -> match p with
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
    resource_count = StringMap.cardinal !State.resources;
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
  State.dir := game_file_dir;
  parse_file Trg_parser.main Trg_lexer.start path
  |> wrap
  |> Load.load_game
  |> format_game_setup
  |> Result.ok
) with
| Failure(None,ln,msg) -> Error(format_failure (Failure(Some path, ln, msg)))
| Failure _ as f -> Error(format_failure f)


let _ = Callback.register "compile_game_file" compile_game_file
let _ = Callback.register "compile_player_file" (fun path team -> compile_player_file path team)
