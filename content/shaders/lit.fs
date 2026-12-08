#version 330 core

in vec3 FragPos;
in vec3 Normal;
in vec2 TexCoord;

out vec4 FragColor;

uniform vec3      objectColor;
uniform vec3      lightColor;
uniform vec3      lightPos;
uniform vec3      viewPos;
uniform float     ambientStrength;
uniform float     specularStrength;
uniform bool      useTexture;
uniform sampler2D diffuseTexture;

void main()
{
    vec3 base = objectColor;
    if (useTexture)
        base *= texture(diffuseTexture, TexCoord).rgb;

    vec3 norm       = normalize(Normal);
    vec3 lightDir   = normalize(lightPos - FragPos);
    vec3 viewDir    = normalize(viewPos - FragPos);
    vec3 reflectDir = reflect(-lightDir, norm);

    float diffuse  = max(dot(norm, lightDir), 0.0);
    float specular = specularStrength * pow(max(dot(viewDir, reflectDir), 0.0), 32.0);

    vec3 lighting = (ambientStrength + diffuse + specular) * lightColor;
    FragColor = vec4(lighting * base, 1.0);
}
