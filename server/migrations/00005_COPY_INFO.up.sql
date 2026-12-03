alter table notes add column copied_from bigint references notes(id) on delete set null;
