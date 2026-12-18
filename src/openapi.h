#pragma once

// Our own description of the routes this firmware actually serves.
static const char kOpenApi[] = R"json({
"openapi":"3.0.3",
"info":{"title":"tune-display Device API","version":"0.2.0",
"description":"LAN API compatible with Tuneshine clients. Extension: metadata may carry duration (seconds)."},
"paths":{
"/health":{"get":{"summary":"Health check","responses":{"200":{"description":"Alive"}}}},
"/openapi.json":{"get":{"summary":"This description","responses":{"200":{"description":"OpenAPI document"}}}},
"/state":{"get":{"summary":"Device state","responses":{"200":{"description":"name, firmwareVersion, hardwareId, config, imageSource, localMetadata, remoteMetadata"}}}},
"/image":{
"post":{"summary":"Show an image","requestBody":{"required":true,"content":{
"multipart/form-data":{"schema":{"type":"object","required":["image"],"properties":{
"image":{"type":"string","format":"binary","description":"64x64 WebP, static or animated, up to 256 KB"},
"metadata":{"type":"string","description":"JSON TrackMetadata"}}}}},
"application/json":{"schema":{"$ref":"#/components/schemas/ImageUrlRequest"}}}},
"responses":{"200":{"description":"Accepted; download errors appear in lastImageError"},"400":{"description":"Invalid request"},"409":{"description":"Metadata only, but there is no local image"},"413":{"description":"Too large"}}},
"delete":{"summary":"Remove the local image","requestBody":{"required":false,"content":{"application/json":{"schema":{"$ref":"#/components/schemas/TrackMetadata"}}}},"responses":{"200":{"description":"Removed"}}}},
"/brightness":{"post":{"summary":"Set brightness, capped at 50","requestBody":{"required":true,"content":{"application/json":{"schema":{"type":"object","minProperties":1,"properties":{
"active":{"type":"integer","minimum":1,"maximum":100},"idle":{"type":"integer","minimum":1,"maximum":100}}}}}},
"responses":{"200":{"description":"Updated"},"400":{"description":"Invalid request"}}}},
"/artwork":{"get":{"summary":"Current local image","responses":{"200":{"description":"Image data"},"404":{"description":"None"}}},
"head":{"summary":"Whether an image exists","responses":{"200":{"description":"Exists"},"404":{"description":"None"}}}}
},
"components":{"schemas":{
"TrackMetadata":{"type":"object","properties":{"trackName":{"type":"string"},"artistName":{"type":"string"},"albumName":{"type":"string"},"serviceName":{"type":"string"},"itemId":{"type":"string"},"idle":{"type":"boolean"},
"duration":{"type":"number","description":"Track length in seconds; the image is removed after it"}}},
"ImageUrlRequest":{"allOf":[{"$ref":"#/components/schemas/TrackMetadata"},{"type":"object","properties":{
"imageUrl":{"type":"string","description":"http:// URL of a WebP, PNG or JPEG up to 256 KB and 1000 px"},
"timeoutMs":{"type":"integer","minimum":1,"maximum":60000,"default":10000}}}]}
}}
})json";
