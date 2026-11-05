There are two ways to do session management, which are server side and client side sessions. Server side session management makes certain things easier such as session revokation and expiration. When a user logs off we can simply revoke the token, but if the state is client side then knowing if a token is valid becomes difficult.

## Centralized Session Management: Implementation
Once a users login is authenticated the server will record their state and generate a cryptographically secure session ID associated with the state. The ID will be sent to the client and stored on the client. Each time the client makes a request to the server the id will be included, and the server will use the state to determine what the client is allowed to do.

## Attacks
The main attacks are session hijacking, session fixation and attacks on the client. TLS and cryptographically secure ids protect against hijacking and session fixation can be resolved by regenerating the id each login.




Any other details can use [https://developer.mozilla.org/en-US/docs/Web/Security]() as a reference. (Just found this after writing everything)
