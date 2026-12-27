open Exceptions

module StringSet = Set.Make(String)
module StringMap = Map.Make(String)
module IntMap = Map.Make(Int)

let identity a = a

let return a _ = a

type environment = string list

type int_generator = { mutable next : int }
let cache_key_counter = ({next = 0}) 
let cache_key () = cache_key_counter.next <- cache_key_counter.next + 1 ; cache_key_counter.next

let curry f a b = f (a,b)
let uncurry f (a,b) = f a b

let (<<) f g x = f(g(x))
let (>>) g f x = f(g(x))

(* TODO: Better function? *)
let rec pow a = function
  | 0 -> 1
  | 1 -> a
  | n -> 
    let b = pow a (n / 2) in
    b * b * (if n mod 2 = 0 then 1 else a)

(* Labels *)
type label_context = {
  mutable next: int;
  mutable name: string;
}

let lg = ( {next = 0; name = ""} )

let label_context () = string_of_int lg.next ^ "_" ^ lg.name

let new_label_context name =
  lg.next <- lg.next+1 ; lg.name <- name

let label name = label_context () ^ "_" ^ name


(* Lookup *)
let rec lookup f l =
  match l with
  | [] -> None
  | h::t -> ( match f h with
    | None -> lookup f t
    | a -> a
  )

let lookup_i f l =
  let rec aux l i =
    match l with
    | [] -> None
    | h::t -> ( match f i h with
      | None -> aux t (i-1)
      | a -> a
    )
  in
  aux l ((List.length l)-1)

let struct_field field params =
  let rec aux ps c =
    match ps with
    | [] -> raise_failure ("No such field '" ^ field ^ "'")
    | (vmod,ty,n)::t -> if n = field then (vmod,ty,c) else aux t (c+1)
  in
  aux params 0

(* Files *)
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
let absolute dir file = 
  if Filename.is_relative file then Filename.concat dir file else file