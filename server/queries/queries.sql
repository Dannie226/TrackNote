-- name: GetSubjectUserID :one
select user_id from user_oicd_auth where unique_id=$1 and issuer=$2;

-- name: GetBasicInfoByUsername :one
select user_id, username, password_salt, password_hash, verify_string from user_basic_auth where username_hash=$1;

-- name: HasBasicInfo :one
select exists (select 1 from user_basic_auth where username_hash=$1);

-- name: CreateBasicInfo :exec
insert into user_basic_auth (
    user_id,
    email_hash,
    email,
    username_hash,
    username,
    password_hash,
    password_salt,
    verify_string,
    verify_expiry
) values ($1, $2, $3, $4, $5, $6, $7, $8, $9);

-- name: CreateOICDInfo :exec
insert into user_oicd_auth (user_id, issuer, unique_id) values ($1, $2, $3);

-- name: CreateUser :one
insert into users(key_id) values ($1) returning id;

-- name: AddOICDAuthState :exec
insert into oicd_auth_states (issuer, state) values ($1, $2);

-- name: DeleteOICDAuthState :execrows
delete from oicd_auth_states where state=$1 and issuer=$2;

-- name: ValidateUserSession :one
select id from users where session_id=$1 and session_expiry>=now();

-- name: SetUserSession :exec
update users set session_id=$1, session_expiry=$2 where id=$3;

-- name: ResetSessionExpiry :exec
update users set session_expiry=sqlc.arg(expiry) where id=sqlc.arg(id);

-- name: GetKey :one
select id, key_cipher from keys where name=$1;

-- name: AddKey :one
insert into keys (name, key_cipher) values ($1, $2) returning id;

-- name: HasKey :one
select exists (select 1 from keys where name=$1);
