mod reference;
mod response;
mod simulator;
mod vector_validation;

fn main() -> Result<(), Box<dyn std::error::Error>> {
    let executable = std::env::var_os("SIMTLAB_EXECUTABLE")
        .map(std::path::PathBuf::from)
        .unwrap_or_else(|| {
            std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("../build/simtlab")
        });
    let validated_cases = vector_validation::validate_vectors(&executable)?;
    println!(
        "validated {validated_cases} vector cases against {}",
        executable.display()
    );
    Ok(())
}
