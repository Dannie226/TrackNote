create table user_sessions (
    user_id bigint primary key references users(id) on delete cascade,
    session_id bytea not null unique,
    session_expiry timestamptz not null
);

alter table users drop column session_id;
alter table users drop column session_expiry;
