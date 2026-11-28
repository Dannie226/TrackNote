alter table users add column session_id bytea unique;
alter table users add column session_expiry timestamptz;

drop table user_sessions;
