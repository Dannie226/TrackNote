create table keys (
    id bigserial primary key,
    name text not null unique,
    key_cipher bytea not null
);

create table users (
    id bigserial primary key,
    email_hash bytea not null unique,
    email bytea not null,
    session_id bytea unique,
    session_expiry timestamptz
);

create table user_basic_auth (
    user_id bigint primary key references users(id) on delete cascade,

    username_hash bytea not null unique,
    username bytea not null,
    password_hash bytea not null,
    password_salt bytea not null unique,
    verify_string text unique,
    verify_expiry timestamptz
);

create table oidc_auth_states (
    issuer text not null,
    state bytea not null unique,
    client_nonce bytea not null unique
);

create table user_oidc_auth (
    user_id bigint primary key references users(id) on delete cascade,

    issuer text not null,
    unique_id text not null,

    unique (issuer, unique_id)
);

create table notes (
    id bigserial primary key,
    key bytea not null,
    iv  bytea not null,
    owner bigint not null references users(id) on delete cascade,
    name_hash bytea not null,
    name bytea not null,
    object_id bytea not null unique,
    last_update timestamptz not null,

    unique(owner, name_hash)
);

create table plugins (
    id bigserial primary key,
    key bytea not null,
    iv bytea not null,
    owner bigint not null references users(id) on delete cascade,
    name text not null,
    description text not null,
    checksum bytea not null,
    object_id bytea not null unique,

    unique (owner, name)
);

create extension pg_trgm;
create index plugin_name_search on plugins using GIN(name gin_trgm_ops);

create table upload_tokens (
    id bigserial primary key,
    token bytea not null unique,
    user_id bigint not null references users(id) on delete cascade,
    expiry timestamptz not null
);

create table delete_tokens (
    user_id bigint primary key references users(id) on delete cascade,
    token bytea not null unique,
    expiry timestamptz not null
);

create type permission_level as enum ('Viewer', 'Editor');

create table note_shared_with (
    note_id bigint not null references notes(id) on delete cascade,
    user_id bigint not null references users(id) on delete cascade,
    permission permission_level not null,

    unique (note_id, user_id)
);

create table public_notes (
    note_id bigint primary key references notes(id) on delete cascade,
    public_id text not null unique
);
