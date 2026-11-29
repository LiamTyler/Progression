
function Start()
    local model = AssetManager.GetModel( "kitten" )
    local material = AssetManager.GetMaterial( "default" )
    local GRID_SIZE = 13
    local SPACING = 2
    local START = vec3.scale( -SPACING, vec3.new( GRID_SIZE // 2, -5, GRID_SIZE // 2 ) )
    for X = 0,GRID_SIZE do
        for Y=0,GRID_SIZE do
            for Z=0,GRID_SIZE do
                e = ECS:CreateEntity()
                transform = ECS:Create_Transform( e )
                transform.position = START + vec3.scale( SPACING, vec3.new( X, Y, Z ) )
                transform.rotation = vec3.new( 90, 0, 0 )
                
                modelRenderer = ECS:Create_ModelRenderer( e )
                modelRenderer.model = model
                modelRenderer.materials = { material }
            end
        end
    end
end