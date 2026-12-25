# Spec Delta

## ADDED Requirements

### Requirement: GET /api/shows includes curated variants per show

`GET /api/shows` SHALL include a `variants` array on every show object. Each variant entry SHALL contain `name`, `label`, and `params` from the generated show-variants table, in manifest order. Shows without curated variants SHALL return an empty `variants` array, and existing `name` and `description` fields SHALL remain unchanged.

#### Scenario: Solid show lists its curated variants

- **WHEN** a client requests `GET /api/shows`
- **THEN** the `Solid` show object contains a `variants` array
- **THEN** an entry with `"name":"red"` and `"label":"Red"` carries `"params":{"colors":[[255,0,0]],"gradient":false}`
- **THEN** the order of `Solid` variants matches `scripts/show_variants.json`

#### Scenario: Show with no curated variants

- **WHEN** a client requests `GET /api/shows`
- **THEN** the `ColorRun` and `Jump` show objects contain `"variants":[]`

#### Scenario: Existing show metadata is preserved

- **WHEN** a client requests `GET /api/shows`
- **THEN** every show still carries its `name` and `description` fields with the same values as before this change

### Requirement: POST /api/show accepts a variant selector

`POST /api/show` SHALL accept an optional string `variant` alongside the required `name`. When `variant` matches a curated variant for that show, the device SHALL apply that variant's parameters exactly as if they were supplied in `params`, and persist them in the show configuration.

#### Scenario: Apply Solid red by variant name

- **WHEN** a client sends `POST /api/show` with `{"name":"Solid","variant":"red"}`
- **THEN** the response is the success JSON envelope
- **THEN** the device applies Solid with `{"colors":[[255,0,0]],"gradient":false}`
- **THEN** a subsequent `GET /api/status` reports the Solid show with those parameters

#### Scenario: Apply Rainbow variant by variant name

- **WHEN** a client sends `POST /api/show` with `{"name":"Rainbow","variant":"timefreeze"}`
- **THEN** the device applies the `timefreeze` parameters from the manifest

### Requirement: POST /api/show rejects invalid variant selection

`POST /api/show` SHALL return a `400` JSON error envelope and leave the current show unchanged when `variant` is an empty string, when the show has no matching curated variant, or when `variant` is supplied together with `params`. Unknown show names with a `variant` SHALL also be rejected as invalid variant selection.

#### Scenario: Unknown variant is rejected

- **WHEN** a client sends `POST /api/show` with `{"name":"Solid","variant":"does-not-exist"}`
- **THEN** the response status is `400`
- **THEN** the response JSON has `success: false` and an error naming the unknown variant
- **THEN** the current show and parameters are unchanged

#### Scenario: Variant and params together are rejected

- **WHEN** a client sends `POST /api/show` with `{"name":"Solid","variant":"red","params":{"colors":[[0,0,0]]}}`
- **THEN** the response status is `400`
- **THEN** the response JSON has `success: false`
- **THEN** the show is not changed

#### Scenario: Empty variant is rejected

- **WHEN** a client sends `POST /api/show` with `{"name":"Solid","variant":""}`
- **THEN** the response status is `400`
- **THEN** the response JSON has `success: false`
- **THEN** the show is not changed

#### Scenario: Show without curated variants rejects any variant

- **WHEN** a client sends `POST /api/show` with `{"name":"ColorRun","variant":"red"}`
- **THEN** the response status is `400`
- **THEN** the response JSON has `success: false`
- **THEN** the show is not changed

### Requirement: Variant selection does not alter existing params behavior

Requests to `POST /api/show` that omit `variant` SHALL retain existing behavior: `name` with optional `params` works as before, and `name` with no `params` applies the show's canonical default parameters.

#### Scenario: Existing params request still works

- **WHEN** a client sends `POST /api/show` with `{"name":"Solid","params":{"colors":[[0,0,255]]}}`
- **THEN** the device applies Solid with blue color parameters as before

#### Scenario: Existing default request still works

- **WHEN** a client sends `POST /api/show` with `{"name":"MorseCode"}`
- **THEN** the device applies the show's canonical default parameters as before
