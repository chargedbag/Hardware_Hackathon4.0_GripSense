-- GripSense airport simulator: Supabase tables. Run once in the Supabase SQL editor.
-- Fictional passengers only. The browser uses the anon (public) key; never put the service key in the page.
create table if not exists public.passes (
  id       text primary key,                       -- boarding pass ID, e.g. GS-BP-1001 (max 16 chars: it is written to the tag)
  name     text not null,                          -- max 16 ASCII chars on the tag
  fl       text not null check (fl in ('A','B')),  -- Flight A or Flight B
  flight   text not null,                          -- flight number, max 6 chars
  dest     text not null,
  gate     text not null,
  seat     text,
  carriage text not null check (carriage in ('L','R'))
);
create table if not exists public.checkins (
  id                bigint generated always as identity primary key,
  created_at        timestamptz not null default now(),
  pass_id           text not null references public.passes(id),
  name              text,
  fl                text,
  flight            text,
  carriage          text,
  size              text check (size in ('S','M','L')),   -- from the IR sensors only
  ir                jsonb,      -- {"w1":true,"w2":false,"s1":true,"s2":true}: 45 mm, 85 mm, two seat sensors
  virtual_width_mm  int,        -- width of the bag drawn in the simulation (follows the IR size)
  source            text        -- 'live' (real GLYPH) or 'mock' (simulated board)
);
alter table public.passes   enable row level security;
alter table public.checkins enable row level security;
create policy "read passes"  on public.passes   for select to anon using (true);
create policy "add checkins" on public.checkins for insert to anon with check (true);

insert into public.passes (id, name, fl, flight, dest, gate, seat, carriage) values
  ('GS-BP-1001','Asha Raman',    'A','AI202','Delhi', 'A12','12A','L'),
  ('GS-BP-1002','Vikram Iyer',   'B','6E405','Mumbai','B07','03C','R'),
  ('GS-BP-1003','Meera Krishnan','A','AI202','Delhi', 'A12','21F','L'),
  ('GS-BP-1004','Rahul Menon',   'B','6E405','Mumbai','B07','07B','R'),
  ('GS-BP-1005','Divya Suresh',  'A','AI202','Delhi', 'A12','15D','L'),
  ('GS-BP-1006','Karthik Babu',  'B','6E405','Mumbai','B07','28E','R'),
  ('GS-BP-1007','Priya Nair',    'A','AI202','Delhi', 'A12','09A','L'),
  ('GS-BP-1008','Arjun Prakash', 'B','6E405','Mumbai','B07','17C','R'),
  ('GS-BP-1009','Lakshmi Devi',  'A','AI202','Delhi', 'A12','05F','L'),
  ('GS-BP-1010','Sanjay Kumar',  'B','6E405','Mumbai','B07','22B','R')
on conflict (id) do nothing;

-- To send Flight A to the other carriage for a demo:
-- update public.passes set carriage = 'R' where fl = 'A';
