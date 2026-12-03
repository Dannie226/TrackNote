alter table notes add column copied_from bigint references notes(id) on delete set null;
alter table notes add column copy_date timestamptz;
