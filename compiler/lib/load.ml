open Absyn
open Trg
open Helpers
open Exceptions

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

let load_map tw =
  let map = (match tw.value with
    | TRGArray[TRGInt w; TRGInt h] -> EmptyMap(w,h)
    | TRGString path -> FileMap(absolute !State.dir path, (-1,-1))
    | _ -> expected "map to be a string or an array of two ints" tw
  ) |> check_map
  in
  let (w,h) = get_map_size map in
  State.map_width := w;
  State.map_height := h; 
  map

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

(* Load which resources actually exist from trg *)
(* Likely only doable when trg library is implemented... *)
let load_resource_info tw = match tw.value with
  | TRGArray[TRGInt init; TRGInt max] -> (init, max)
  | TRGInt i -> (i, -1)
  | _ -> expected ("resource to be an int or an array of two ints") tw

(* TODO: duplicate check *)
let load_resources o = o |> map load_string |> List.mapi (fun i name -> (name, i)) |> StringMap.of_list

let load_color o = match o.value with
  | TRGArray[TRGInt r; TRGInt g; TRGInt b] -> 
    let rgb_value v = 
      if 0 <= v && v <= 255 then v
      else expected "a valid RGB value" o
    in
    (rgb_value r, rgb_value g, rgb_value b)
  | _ -> expected "an RGB color" o

let load_coordinate tw = match tw.value with 
  | TRGArray[TRGInt x; TRGInt y] -> (x,y)
  | _ -> expected "a coordinate" tw

let load_files = filter is_string >> map load_string
  
let compute_origin name player team = 
    let result = (fst player + fst team, snd player + snd team) in
    if (
      0 <= fst result && fst result < !State.map_width &&
      0 <= snd result && snd result < !State.map_height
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
  State.team_system_libraries := StringMap.of_list (List.map (fun (TI team) -> (team.name, team.system_library)) teams); 
  State.team_libraries := StringMap.of_list (List.map (fun (TI team) -> (team.name, team.library)) teams); 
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
  match List.filter (fun name -> not(StringMap.mem name !State.properties)) props with
  | [] -> List.fold_left (fun acc p -> Int.logor acc (StringMap.find p !State.properties |> snd)) 0 props
  | nomatch -> expected ("a list of defined property names, but found: " ^ String.concat ", " nomatch) o

let load_connector_properties_value o =
  let props = o |> filter is_string |> map load_string in
  let value = load_properties_value o in
  if List.for_all (fun name -> match StringMap.find name !State.properties with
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
  | TRGString event when StringMap.mem event !State.event_templates -> event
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

let property_bit props =
  List.fold_left (fun (i,res) (n,p) -> match p with
    | CompoundProperty _ -> (i, (n,(p,0))::res)
    | _ -> (i+1, (n,(p,Int.shift_left 1 i))::res)
  ) (0,[]) props |> snd

let load_properties o = mapo load_property o

let load_player_events o = PES {
  shared_start_turn = o |> entry "shared_start_turn" |> default (TRGArray []) |> load_event_reference_list;
  start_turn = o |> entry "start_turn" |> default (TRGArray []) |> load_event_reference_list;
  end_turn = o |> entry "end_turn" |> default (TRGArray []) |> load_event_reference_list;
  shared_end_turn = o |> entry "shared_end_turn" |> default (TRGArray []) |> load_event_reference_list;
}

let load_game o : game_setup = 
  State.auto_resize := (o |> entry "auto_resize" |> default (TRGBool true) |> load_bool);
  State.features := (o |> entry "features" |> default (TRGBool false) |> load_features);
  State.settings := (o |> entry "settings" |> default (TRGObject StringMap.empty));

  let properties = o |> entry "properties" |> load_properties in
  let property_map = properties |> property_bit |> StringMap.of_list in

  let resources = o |> entry "resources" |> load_resources in

  State.properties := property_map;
  State.resources := resources;
  State.system_library := o |> entry "system_library" |> optional_load load_string;
  State.shared_library := o |> entry "library" |> optional_load load_string;
  State.size_limit := o |> entry "program_size_limit" |> default (TRGInt (-1)) |> load_int;
  State.stack_size := o |> entry "stack_size" |> default (TRGInt 1000) |> load_int;
  
  let event_templates = o |> entry "events" |> load_event_templates in
  State.event_templates := event_templates |> List.mapi (fun i ((ET e) as et) -> (e.name, (et, i))) |> StringMap.of_list ;
  State.events := Const("event", Expr(StructureLiteral(List.mapi (fun i (ET e) -> StructureElement(Some e.name, Expr(Int i,0))) event_templates),0));

  let tile_templates = o |> entry "tiles" |> default (TRGObject StringMap.empty) |> load_tile_templates in
  State.tile_templates := tile_templates |> List.mapi (fun i ((TT t) as tt) -> (t.name, (tt, i))) |> StringMap.of_list ;
  State.tiles := Const("tile", Expr(StructureLiteral(List.mapi (fun i (TT t) -> StructureElement(Some t.name, Expr(Int i,0))) tile_templates),0));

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
    setting_overwrites = load_settings !State.settings;
    debug = o |> entry "debug" |> default (TRGBool false) |> load_bool;
    viewport = o |> entry "viewport" |> default (TRGArray[TRGInt 20; TRGInt 20]) |> load_viewport;
    auto_start = o |> entry "auto_start" |> default (TRGBool true) |> load_bool;
    feed_width = o |> entry "feed_width" |> default (TRGInt 16) |> load_feed_width;
    feed = o |> entry "feed" |> default (TRGBool true) |> load_bool;
    event_templates = event_templates;
    tile_templates = tile_templates;
    player_events = o |> entry "player_events" |> default (TRGObject StringMap.empty) |> load_player_events;
  }
